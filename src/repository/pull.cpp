#include "repository/pull.h"
#include "git/transfer.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>

namespace
{
/// The commits that FETCH_HEAD marks for merging, as "git pull" reads them. Each line has the id, "not-for-merge" or nothing, and a description,
/// separated by tabs.
QList<QByteArray> readFetched(const QDir &gitDirectory)
{
    QFile file(gitDirectory.filePath(QStringLiteral("FETCH_HEAD")));
    QList<QByteArray> ids;
    if (file.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> lines = file.readAll().split('\n');
        for (const QByteArray &line : lines) {
            if (const QList<QByteArray> fields = line.split('\t'); fields.size() > 2 && fields[1].isEmpty()) {
                ids << fields[0];
            }
        }
    }
    return ids;
}

GitError explain(const QString &reason)
{
    return {.command = {}, .output = reason};
}

/// Finds out whether @p remoteBranch, a full name, points at the fetched commit, and whether commits were removed from it.
void findTracking(const GitRunner &git, FetchedBranch fetched, const QByteArray &remoteBranch, const Repository::Callback<FetchedBranch> &done)
{
    const QByteArray id = fetched.commit.id.toLatin1();
    const QByteArray head = fetched.currentCommit.toLatin1();
    git.runChange({"rev-parse", "--verify", "--quiet", remoteBranch}, [=](const GitResult &tracking) mutable {
        // The remote may be configured not to keep this branch here, or to keep it under another name.
        const bool isTracked = tracking.ok() && tracking.output.trimmed() == id;
        fetched.revision = isTracked ? remoteBranch : id;
        if (!isTracked || fetched.canFastForward) {
            done(fetched);
            return;
        }
        // This looks through the commits that the remote branch pointed at before.
        git.runChange({"merge-base", "--fork-point", remoteBranch, head}, [=](const GitResult &forkPoint) mutable {
            if (!forkPoint.ok()) {
                done(fetched);
                return;
            }
            git.runChange({"merge-base", "--is-ancestor", forkPoint.output.trimmed(), id}, [=](const GitResult &kept) mutable {
                fetched.wasRewritten = kept.exitCode == 1;
                done(fetched);
            });
        });
    });
}

/// Finds out how the current branch relates to the fetched commit. Expects currentCommit and commit.id.
void describe(const GitRunner &git, FetchedBranch fetched, const PullSource &source, const Repository::Callback<FetchedBranch> &done)
{
    const QByteArray id = fetched.commit.id.toLatin1();
    const QByteArray head = fetched.currentCommit.toLatin1();
    const QByteArray remoteBranch = (source.isLocal() ? "refs/heads/" : "refs/remotes/") + source.name().toUtf8();

    git.runChange({"log", "-1", "--format=%h%x00%s", "--no-show-signature", "--no-color", "--encoding=UTF-8", id, "--"}, [=](const GitResult &log) mutable {
        if (!log.ok()) {
            done(std::unexpected(log.error));
            return;
        }
        const QList<QByteArray> fields = log.output.trimmed().split('\0');
        fetched.commit.shortId = QString::fromLatin1(fields.value(0));
        fetched.commit.subject = QString::fromUtf8(fields.value(1));

        git.runChange({"merge-base", "--is-ancestor", head, id}, [=](const GitResult &ancestor) mutable {
            // Exit code 1 means that it isn't one.
            if (!ancestor.ok() && ancestor.exitCode != 1) {
                done(std::unexpected(ancestor.error));
                return;
            }
            fetched.canFastForward = ancestor.ok();

            git.runChange({"merge-base", "--is-ancestor", id, head}, [=](const GitResult &contained) mutable {
                fetched.isContained = contained.ok();
                findTracking(git, fetched, remoteBranch, done);
            });
        });
    });
}
}

void Repository::fetchForPull(const PullSource &source, const Head &head, const std::shared_ptr<Transfer> &transfer, Callback<FetchedBranch> done) const
{
    GitArguments arguments{"fetch", "--progress", "--", source.remote.toUtf8()};
    if (!source.isUpstream) {
        arguments << "refs/heads/" + source.branch.toUtf8();
    }
    m_git.runTransfer(transfer, arguments, [=, repository = *this](const GitResult &fetch) {
        // The merge that comes next can't be cancelled, so this has to notice it until the end.
        const Callback<FetchedBranch> finish = [transfer, done](const std::expected<FetchedBranch, GitError> &result) {
            done(result && transfer->isCancelled() ? std::unexpected(GitError{}) : result);
        };
        if (!fetch.ok()) {
            finish(std::unexpected(fetch.error));
            return;
        }
        const QList<QByteArray> ids = readFetched(QDir(repository.m_gitDirectory));
        if (ids.isEmpty()) {
            finish(std::unexpected(explain(source.isLocal() ? i18n("There is no local branch “%1” any more.", source.branch)
                                                            : i18n("“%1” has no branch “%2”. It may have been deleted there.", source.remote, source.branch))));
            return;
        }
        if (ids.size() > 1) {
            finish(std::unexpected(explain(i18n("“%1” is configured to pull from several branches at once.", head.branch))));
            return;
        }
        readWithinChange<Head>(
            [repository](const auto &read) {
                return repository.loadHead(read);
            },
            [=](const std::expected<Head, GitError> &now) {
                if (!now) {
                    finish(std::unexpected(now.error()));
                } else if (now->branch != head.branch) {
                    finish(std::unexpected(explain(i18n("Another branch was checked out during the fetch, so nothing was merged or rebased."))));
                } else {
                    describe(repository.m_git,
                             {.currentCommit = now->commit,
                              .commit = {.id = QString::fromLatin1(ids.first()), .shortId = {}, .subject = {}, .author = {}, .authorDate = {}, .parents = {}}},
                             source,
                             finish);
                }
            });
    });
}
