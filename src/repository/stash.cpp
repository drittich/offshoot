#include "repository/stash.h"
#include "repository/pathtext.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <utility>

namespace
{
GitError explained(GitError error, const QString &explanation)
{
    error.output = error.output.isEmpty() ? explanation : explanation + QStringLiteral("\n\n") + error.output;
    return error;
}

QString pathLines(const QList<QByteArray> &paths)
{
    QStringList lines;
    for (const QByteArray &path : paths) {
        lines << pathText(path);
    }
    return lines.join(QLatin1Char('\n'));
}

/// Splits output in which a NUL ends each path.
QList<QByteArray> parsePaths(const QByteArray &output)
{
    QList<QByteArray> paths = output.split('\0');
    paths.removeAll({});
    return paths;
}

/// Lists the untracked files of a stash. Git can stash a file as both tracked and untracked; that counts as tracked.
GitArguments untrackedFilesCommand(const Ref &stash)
{
    return {"diff-tree", "-r", "-z", "--name-only", "--diff-filter=A", stash.commit.toLatin1(), stash.untracked.toLatin1()};
}

/// Finds the current number of a stash. Numbers change whenever a stash is added or dropped, also by other programs.
void findStash(const GitRunner &git, const Ref &stash, const Repository::Callback<qsizetype> &done)
{
    git.runChange({"stash", "list", "-z", "--no-show-signature", "--format=%H"}, [stash, done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        const qsizetype number = parsePaths(result.output).indexOf(stash.commit.toLatin1());
        if (number < 0) {
            done(std::unexpected(GitError{.command = {}, .output = i18n("This stash no longer exists. Nothing was changed.")}));
            return;
        }
        done(number);
    });
}

/// Puts back a stash that was dropped instead of the chosen one, then reports what happened.
void putBack(const GitRunner &git, const QByteArray &commit, const Repository::Callback<void> &done)
{
    git.runChange({"log", "-1", "--no-show-signature", "--encoding=UTF-8", "--format=%s", commit}, [git, commit, done](const GitResult &result) {
        git.runChange({"stash", "store", "--message=" + result.output.trimmed(), commit}, [commit, done](const GitResult &result) {
            const QString reason = i18n("Another program changed the stashes at the same moment. The chosen stash was not dropped.");
            if (result.ok()) {
                done(std::unexpected(GitError{.command = {}, .output = reason}));
            } else {
                done(std::unexpected(explained(result.error,
                                               reason + QLatin1Char('\n')
                                                   + i18n("Another stash was dropped instead. To get it back, run: git stash store %1", QString::fromLatin1(commit)))));
            }
        });
    });
}

void drop(const GitRunner &git, const Ref &stash, const Repository::Callback<void> &done)
{
    findStash(git, stash, [git, stash, done](const std::expected<qsizetype, GitError> &number) {
        if (!number) {
            done(std::unexpected(number.error()));
            return;
        }
        // Git can only drop a stash by its number, which may have changed since the line above. It does say what it dropped.
        git.runChange({"stash", "drop", "stash@{" + QByteArray::number(*number) + '}'}, [git, stash, done](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            static const QRegularExpression droppedCommit(QStringLiteral("\\(([0-9a-f]{40,64})\\)\\s*$"));
            const QString dropped = droppedCommit.match(QString::fromLatin1(result.output)).captured(1);
            if (dropped.isEmpty() || dropped == stash.commit) {
                done({});
            } else {
                putBack(git, dropped.toLatin1(), done);
            }
        });
    });
}

/// Applies a stash, and may drop it afterwards. Each step starts the next.
class ApplyStash : public std::enable_shared_from_this<ApplyStash>
{
public:
    ApplyStash(const GitRunner &git, const QString &root, const Ref &stash, Repository::Callback<void> done)
        : m_git(git)
        , m_root(root)
        , m_stash(stash)
        , m_done(std::move(done))
    {
    }

    void start(bool onlyIfLatest, bool dropAfterwards)
    {
        m_dropAfterwards = dropAfterwards;
        findStash(m_git, m_stash, [self = shared_from_this(), onlyIfLatest](const std::expected<qsizetype, GitError> &number) {
            if (!number) {
                self->m_done(std::unexpected(number.error()));
            } else if (onlyIfLatest && *number != 0) {
                self->refuse(i18n("“%1” is no longer the latest stash, because another one was created. Nothing was changed.", self->m_stash.message));
            } else {
                self->checkConflicts();
            }
        });
    }

private:
    inline static const GitArguments conflictsCommand{"diff", "--name-only", "--diff-filter=U", "-z", "--no-ext-diff", "--no-relative"};

    void refuse(const QString &reason)
    {
        m_done(std::unexpected(GitError{.command = {}, .output = reason}));
    }

    /// Runs a command whose failure ends everything.
    void read(const GitArguments &arguments, const std::function<void(const QByteArray &)> &then)
    {
        m_git.runChange(arguments, [self = shared_from_this(), then](const GitResult &result) {
            if (result.ok()) {
                then(result.output);
            } else {
                self->m_done(std::unexpected(result.error));
            }
        });
    }

    /// Git refuses while there are conflicts. Finding them first also shows later which ones are the stash's.
    void checkConflicts()
    {
        read(conflictsCommand, [this](const QByteArray &output) {
            if (const QList<QByteArray> conflicts = parsePaths(output); !conflicts.isEmpty()) {
                refuse(i18n("These files have unresolved conflicts. Resolve them first. Nothing was changed.\n%1", pathLines(conflicts)));
            } else {
                checkUntracked();
            }
        });
    }

    /// Git would notice an untracked file in the way only after restoring everything else.
    void checkUntracked()
    {
        if (m_stash.untracked.isEmpty()) {
            checkStaged();
            return;
        }
        read(untrackedFilesCommand(m_stash), [this](const QByteArray &output) {
            QList<QByteArray> existing = parsePaths(output);
            existing.removeIf([directory = QDir(m_root)](const QByteArray &path) {
                const QFileInfo file(directory.filePath(QFile::decodeName(path)));
                return !file.exists() && !file.isSymLink();
            });
            if (existing.isEmpty()) {
                checkStaged();
            } else {
                refuse(i18n("The stash holds untracked files that already exist here. Move or rename these first. Nothing was changed.\n%1",
                            pathLines(existing)));
            }
        });
    }

    /// Restoring what was staged goes wrong if something else is staged now: Git then fails, and has already unstaged that.
    void checkStaged()
    {
        m_git.runChange({"diff", "--cached", "--quiet", "--no-ext-diff"}, [self = shared_from_this()](const GitResult &result) {
            if (result.ok() || result.exitCode == 1) {
                self->apply(result.ok());
            } else {
                self->m_done(std::unexpected(result.error));
            }
        });
    }

    void apply(bool restoreStaged)
    {
        GitArguments arguments{"stash", "apply"};
        if (restoreStaged) {
            arguments << "--index";
        }
        m_git.runChange(arguments << m_stash.commit.toLatin1(), [self = shared_from_this(), restoreStaged](const GitResult &result) {
            if (result.ok()) {
                self->finish();
                return;
            }
            self->read(conflictsCommand, [self, restoreStaged, error = result.error](const QByteArray &output) {
                const QList<QByteArray> conflicts = parsePaths(output);
                if (!conflicts.isEmpty()) {
                    self->m_done(std::unexpected(
                        explained(error, i18n("The stash was kept, because it conflicts with the current version of these files:\n%1", pathLines(conflicts)))));
                } else if (restoreStaged) {
                    // The staged changes alone may not fit any more. Git changes nothing then, and without them it can show conflicts.
                    self->apply(false);
                } else {
                    self->m_done(std::unexpected(explained(error, i18n("The stash was kept."))));
                }
            });
        });
    }

    void finish()
    {
        if (!m_dropAfterwards) {
            m_done({});
            return;
        }
        drop(m_git, m_stash, [self = shared_from_this()](const std::expected<void, GitError> &result) {
            if (result) {
                self->m_done({});
            } else {
                self->m_done(std::unexpected(explained(result.error(), i18n("The changes were applied, but the stash could not be dropped."))));
            }
        });
    }

    GitRunner m_git;
    QString m_root;
    Ref m_stash;
    Repository::Callback<void> m_done;
    bool m_dropAfterwards = false;
};
}

void pushStash(const GitRunner &git, const QString &message, bool includeUntracked, Repository::Callback<QByteArray> done)
{
    GitArguments push{"stash", "push"};
    if (includeUntracked) {
        push << "--include-untracked";
    }
    if (!message.isEmpty()) {
        push << "--message=" + message.toUtf8();
    }
    // Git's exit code doesn't say whether there was anything to stash.
    git.runChange(latestStashArguments, [git, push, done](const GitResult &before) {
        git.runChange(push, [git, done, before = before.output.trimmed()](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            git.runChange(latestStashArguments, [done, before](const GitResult &after) {
                const QByteArray stash = after.output.trimmed();
                done(stash == before ? QByteArray() : stash);
            });
        });
    });
}

Request Repository::loadStashFiles(const Ref &stash, Callback<QList<QByteArray>> done) const
{
    const auto request = GitRunner::newRequest();
    const GitArguments listTracked{"diff-tree", "-r", "-M", "-z", "--name-only", stash.base.toLatin1(), stash.commit.toLatin1()};
    m_git.run(request, listTracked, [weak = std::weak_ptr(request), git = m_git, stash, done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        const QList<QByteArray> tracked = parsePaths(result.output);
        if (stash.untracked.isEmpty()) {
            done(tracked);
            return;
        }
        git.run(weak.lock(), untrackedFilesCommand(stash), [tracked, done](const GitResult &result) {
            if (result.ok()) {
                done(tracked + parsePaths(result.output));
            } else {
                done(std::unexpected(result.error));
            }
        });
    });
    return Request(request);
}

void Repository::stash(const QString &message, bool includeUntracked, Callback<void> done) const
{
    unlessOperationUnfinished(done, [message, includeUntracked, done, git = m_git] {
        pushStash(git, message, includeUntracked, [done](const std::expected<QByteArray, GitError> &stash) {
            if (stash) {
                done({});
            } else {
                done(std::unexpected(stash.error()));
            }
        });
    });
}

void Repository::applyStash(const Ref &stash, Callback<void> done) const
{
    std::make_shared<ApplyStash>(m_git, m_root, stash, done)->start(false, false);
}

void Repository::popStash(const Ref &stash, bool onlyIfLatest, Callback<void> done) const
{
    std::make_shared<ApplyStash>(m_git, m_root, stash, done)->start(onlyIfLatest, true);
}

void Repository::dropStash(const Ref &stash, Callback<void> done) const
{
    drop(m_git, stash, done);
}
