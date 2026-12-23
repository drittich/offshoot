#include "repository/rebase.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>

#include <algorithm>
#include <utility>

namespace
{
using Done = Repository::Callback<RebaseOutcome>;

/// Whether Git is in the middle of a rebase.
bool isRebasing(const QDir &gitDirectory)
{
    return gitDirectory.exists(QStringLiteral("rebase-merge")) || gitDirectory.exists(QStringLiteral("rebase-apply"));
}

/// For a step before the rebase, which only calls back if it fails.
Repository::Callback<void> failureOnly(const Done &done)
{
    return [done](const std::expected<void, GitError> &result) {
        if (!result) {
            done(std::unexpected(result.error()));
        }
    };
}

QByteArray read(const QDir &directory, const char *name)
{
    QFile file(directory.filePath(QLatin1String(name)));
    return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
}

/// The number of the step that an unfinished rebase is at. Empty if there is none.
QByteArray currentStep(const QDir &gitDirectory)
{
    const QByteArray step = read(gitDirectory, "rebase-merge/msgnum");
    return step.isEmpty() ? read(gitDirectory, "rebase-apply/next") : step;
}

/// Which commits a rebase should bring into the branch.
struct Expected {
    QByteArray onto = {};
    /// The arguments and the input that make "git log" list the commits as they were, oldest first. Without arguments, there are none to look for.
    GitArguments selection = {};
    QByteArray input = {};
};

/// Finds out what the unfinished rebase should bring in, which has to happen before it goes on, because Git deletes these files at the end.
Expected readExpected(const QDir &gitDirectory)
{
    const QDir state(gitDirectory.filePath(QStringLiteral("rebase-merge")));
    // The other backend never drops a commit that became empty, but stops there. And without the original dates, commits can't be told apart.
    if (!state.exists() || state.exists(QStringLiteral("ignore_date"))) {
        return {};
    }
    // What an interactive rebase does with other commits, such as combining them, is what the user asked for.
    QByteArray picked;
    const QList<QByteArray> lines = QByteArray(read(state, "done") + '\n' + read(state, "git-rebase-todo")).split('\n');
    for (const QByteArray &line : lines) {
        if (const QList<QByteArray> words = line.split(' '); words.size() > 1 && (words[0] == "pick" || words[0] == "p")) {
            picked += words[1] + '\n';
        }
    }
    return picked.isEmpty() ? Expected{} : Expected{.onto = read(state, "onto"), .selection = {"--no-walk=unsorted", "--stdin"}, .input = picked};
}

/// A commit with what a rebase normally keeps of it.
struct RebasedCommit {
    Commit commit;
    /// Who wrote it and when.
    QByteArray origin;
};

const GitArguments logCommits{"log", "-z", "--format=%H%x00%h%x00%s%x00%an <%ae> %at", "--no-show-signature", "--no-color", "--encoding=UTF-8"};

QList<RebasedCommit> parseCommits(const QByteArray &output)
{
    QList<RebasedCommit> commits;
    const QList<QByteArray> fields = output.split('\0');
    for (qsizetype first = 0; first + 3 < fields.size(); first += 4) {
        commits.append({
            .commit = {.id = QString::fromLatin1(fields[first]),
                       .shortId = QString::fromLatin1(fields[first + 1]),
                       .subject = QString::fromUtf8(fields[first + 2]),
                       .author = {},
                       .authorDate = {},
                       .parents = {}},
            .origin = fields[first + 3],
        });
    }
    return commits;
}

/// The commits of @p expected that have no counterpart in @p present.
QList<Commit> missing(QList<RebasedCommit> expected, QList<RebasedCommit> present)
{
    const auto isSameSubject = [](const RebasedCommit &a, const RebasedCommit &b) {
        return a.commit.subject == b.commit.subject;
    };
    const auto isSameOrigin = [](const RebasedCommit &a, const RebasedCommit &b) {
        return a.origin == b.origin;
    };
    const auto removePairs = [&](const auto &isPair) {
        expected.removeIf([&](const RebasedCommit &commit) {
            const auto counterpart = std::ranges::find_if(present, [&](const RebasedCommit &other) {
                return isPair(commit, other);
            });
            if (counterpart == present.end()) {
                return false;
            }
            present.erase(counterpart);
            return true;
        });
    };
    // The best matches first. The user may have changed a message, or committed by hand.
    removePairs([&](const auto &a, const auto &b) {
        return isSameOrigin(a, b) && isSameSubject(a, b);
    });
    removePairs(isSameOrigin);
    removePairs(isSameSubject);
    QList<Commit> commits;
    for (const RebasedCommit &commit : std::as_const(expected)) {
        commits << commit.commit;
    }
    return commits;
}

/// Reports a rebase that is complete.
void reportFinished(const GitRunner &git, const Expected &expected, const Done &done)
{
    if (expected.selection.isEmpty()) {
        done(RebaseOutcome{.isFinished = true});
        return;
    }
    git.runChange(
        logCommits + expected.selection,
        [=](const GitResult &before) {
            git.runChange(logCommits + GitArguments{expected.onto + "..HEAD", "--"}, [=](const GitResult &after) {
                RebaseOutcome outcome{.isFinished = true};
                // The rebase itself has succeeded, so a failure to read isn't one of the rebase.
                if (before.ok() && after.ok()) {
                    outcome.leftOut = missing(parseCommits(before.output), parseCommits(after.output));
                }
                done(outcome);
            });
        },
        expected.input);
}

/// Runs a command that starts a rebase or goes on with it, and finds out where that led.
void runRebase(const GitRunner &git, const QDir &gitDirectory, const GitArguments &arguments, const Expected &expected, const Done &done)
{
    git.runChange(arguments, [=, previousStep = currentStep(gitDirectory)](const GitResult &rebase) {
        if (!isRebasing(gitDirectory)) {
            if (rebase.ok()) {
                reportFinished(git, expected, done);
            } else {
                done(std::unexpected(rebase.error));
            }
            return;
        }
        if (rebase.ok()) {
            done(RebaseOutcome{});
            return;
        }
        if (currentStep(gitDirectory) == previousStep) {
            // Files may be in conflict, but they were before.
            done(std::unexpected(rebase.error));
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
    unlessOperationUnfinished(failureOnly(done), [=, repository = *this] {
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
                const Expected expected{
                    .onto = onto.toLatin1(),
                    .selection = {"--topo-order", "--reverse", "--no-merges", "--right-only", "--cherry-pick", onto.toLatin1() + "..." + head.commit.toLatin1(), "--"},
                };
                runRebase(repository.m_git, QDir(repository.m_gitDirectory), arguments, expected, done);
            });
    });
}

void Repository::continueRebase(Callback<RebaseOutcome> done) const
{
    const QDir gitDirectory(m_gitDirectory);
    // Git would open its editor for the message. GitRunner makes that accept the one it prepared.
    runRebase(m_git, gitDirectory, {"rebase", "--continue"}, readExpected(gitDirectory), done);
}

void Repository::skipRebasedCommit(const Operation &operation, Callback<RebaseOutcome> done) const
{
    Q_ASSERT(operation.kind == Operation::Kind::Rebase && operation.canBeSkipped);
    unlessOperationChanged(operation, failureOnly(done), [done, repository = *this] {
        const QDir gitDirectory(repository.m_gitDirectory);
        runRebase(repository.m_git, gitDirectory, {"rebase", "--skip"}, readExpected(gitDirectory), done);
    });
}
