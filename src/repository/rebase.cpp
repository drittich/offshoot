#include "repository/rebase.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>

namespace
{
using Done = Repository::Callback<RebaseOutcome>;

/// Whether Git is in the middle of a rebase.
bool isRebasing(const QDir &gitDirectory)
{
    return gitDirectory.exists(QStringLiteral("rebase-merge")) || gitDirectory.exists(QStringLiteral("rebase-apply"));
}

/// Runs a command that starts a rebase or goes on with it, and finds out where that led.
void runRebase(const GitRunner &git, const QDir &gitDirectory, const GitArguments &arguments, const Done &done)
{
    git.runChange(arguments, [=](const GitResult &rebase) {
        if (!isRebasing(gitDirectory)) {
            if (rebase.ok()) {
                done(RebaseOutcome{.isFinished = true});
            } else {
                done(std::unexpected(rebase.error));
            }
            return;
        }
        if (rebase.ok()) {
            done(RebaseOutcome{});
            return;
        }
        // Conflicts, or something else such as an untracked file in the way.
        git.runChange({"ls-files", "-z", "--unmerged"}, [rebase, done](const GitResult &unmerged) {
            if (unmerged.ok() && !unmerged.output.isEmpty()) {
                done(RebaseOutcome{});
            } else {
                done(std::unexpected(rebase.error));
            }
        });
    });
}

/// Reads the output of the log in loadRebasePlan(): a mark, the id, its abbreviation, the parents and the subject.
RebasePlan parsePlan(const QByteArray &output)
{
    RebasePlan plan;
    const QList<QByteArray> fields = output.split('\0');
    for (qsizetype first = 0; first + 4 < fields.size(); first += 5) {
        if (fields[first + 3].contains(' ')) {
            ++plan.mergeCount;
            continue;
        }
        const Commit commit{
            .id = QString::fromLatin1(fields[first + 1]),
            .shortId = QString::fromLatin1(fields[first + 2]),
            .subject = QString::fromUtf8(fields[first + 4]),
            .author = {},
            .authorDate = {},
            .parents = {},
        };
        (fields[first] == "=" ? plan.alreadyThere : plan.moved).append(commit);
    }
    return plan;
}
}

Request Repository::loadRebasePlan(const Head &head, const QString &onto, Callback<RebasePlan> done) const
{
    const auto request = GitRunner::newRequest();
    const GitArguments readCommits{"log",
                                   "-z",
                                   "--format=%m%x00%H%x00%h%x00%P%x00%s",
                                   "--no-show-signature",
                                   "--no-color",
                                   "--encoding=UTF-8",
                                   "--topo-order",
                                   "--reverse",
                                   "--right-only",
                                   "--cherry-mark",
                                   onto.toLatin1() + "..." + head.commit.toLatin1(),
                                   "--"};
    m_git.run(request, readCommits, [=, weak = std::weak_ptr(request), git = m_git](const GitResult &commits) {
        if (!commits.ok()) {
            done(std::unexpected(commits.error));
            return;
        }
        git.run(weak.lock(), {"merge-base", "--is-ancestor", onto.toLatin1(), head.commit.toLatin1()}, [=](const GitResult &ancestor) {
            // Exit code 1 means that it isn't one.
            if (!ancestor.ok() && ancestor.exitCode != 1) {
                done(std::unexpected(ancestor.error));
                return;
            }
            RebasePlan plan = parsePlan(commits.output);
            plan.isUpToDate = ancestor.ok() && plan.mergeCount == 0;
            done(plan);
        });
    });
    return Request(request);
}

void Repository::rebase(const Head &head, const QString &onto, Callback<RebaseOutcome> done) const
{
    const auto fail = [done](const std::expected<void, GitError> &result) {
        if (!result) {
            done(std::unexpected(result.error()));
        }
    };
    unlessOperationUnfinished(fail, [=, repository = *this] {
        readWithinChange<Head>(
            [repository](const auto &read) {
                return repository.loadHead(read);
            },
            [=](const std::expected<Head, GitError> &now) {
                if (!now) {
                    done(std::unexpected(now.error()));
                    return;
                }
                if (now->commit != head.commit || now->branch != head.branch) {
                    done(std::unexpected(GitError{
                        .command = {},
                        .output = i18n("HEAD has changed since the preview was shown, so nothing was rebased."),
                    }));
                    return;
                }
                // Each option that the user's configuration could set is given, so that the preview holds.
                const GitArguments arguments{"rebase",
                                             "--merge",
                                             "--no-autostash",
                                             "--no-autosquash",
                                             "--no-fork-point",
                                             "--no-rebase-merges",
                                             "--no-update-refs",
                                             onto.toLatin1()};
                runRebase(repository.m_git, QDir(repository.m_gitDirectory), arguments, done);
            });
    });
}
