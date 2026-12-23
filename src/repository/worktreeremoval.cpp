#include "repository/worktreeremoval.h"
#include "repository/pathtext.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QThreadPool>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <memory>

#include <dirent.h>
#include <sys/stat.h>

namespace
{
GitError problem(const QString &text)
{
    return {.command = {}, .output = text};
}

GitError changedError()
{
    return problem(i18n("Something there has changed since the confirmation was shown, so nothing was removed."));
}

bool exists(const QByteArray &path)
{
    struct stat info;
    return ::lstat(path.constData(), &info) == 0;
}

/// Looks at every file and folder in a worktree without reading the files.
class ContentsReader
{
public:
    std::expected<WorktreeContents, GitError> read(const QByteArray &folder, const QByteArray &gitDirectory)
    {
        readEntry(folder, {}, true);
        // Not everything, because reading the status can already change the index, for example.
        for (const char *name :
             {"HEAD", "MERGE_HEAD", "MERGE_AUTOSTASH", "CHERRY_PICK_HEAD", "REVERT_HEAD", "BISECT_LOG", "rebase-merge", "rebase-apply", "sequencer"}) {
            if (const QByteArray path = gitDirectory + '/' + name; exists(path)) {
                readEntry(path, {}, false);
            }
        }
        if (const QByteArray modules = gitDirectory + "/modules"; exists(modules)) {
            readEntry(modules, {}, true);
        }
        if (!m_error.isEmpty()) {
            return std::unexpected(problem(m_error));
        }
        std::ranges::sort(m_repositories);
        const auto repeated = std::ranges::unique(m_repositories);
        m_repositories.erase(repeated.begin(), repeated.end());
        return WorktreeContents{.fingerprint = m_hash.result(), .repositories = m_repositories};
    }

private:
    void fail(const QByteArray &path)
    {
        if (m_error.isEmpty()) {
            m_error = i18n("%1 could not be read: %2", pathText(path), QString::fromLocal8Bit(std::strerror(errno)));
        }
    }

    /// @p relative is the path to report for a repository. Inside a repository, there is no need to look for more.
    void readEntry(const QByteArray &path, const QByteArray &relative, bool findRepositories)
    {
        struct stat info;
        if (::lstat(path.constData(), &info) != 0) {
            fail(path);
            return;
        }
        m_hash.addData(QByteArrayView(path.constData(), path.size() + 1)); // The final NUL separates it from what follows.
        for (const auto number : {qint64(info.st_dev),
                                  qint64(info.st_ino),
                                  qint64(info.st_mode),
                                  qint64(info.st_size),
                                  qint64(info.st_mtim.tv_sec),
                                  qint64(info.st_mtim.tv_nsec),
                                  qint64(info.st_ctim.tv_sec),
                                  qint64(info.st_ctim.tv_nsec)}) {
            m_hash.addData(QByteArrayView(reinterpret_cast<const char *>(&number), sizeof number));
        }
        if (S_ISDIR(info.st_mode)) {
            readFolder(path, relative, findRepositories);
        }
    }

    void readFolder(const QByteArray &path, const QByteArray &relative, bool findRepositories)
    {
        DIR *folder = ::opendir(path.constData());
        if (!folder) {
            fail(path);
            return;
        }
        QList<QByteArray> names;
        errno = 0;
        while (const dirent *entry = ::readdir(folder)) {
            const QByteArray name = entry->d_name;
            if (name != "." && name != "..") {
                names << name;
            }
        }
        if (errno != 0) {
            fail(path);
        }
        ::closedir(folder);
        std::ranges::sort(names);

        const bool isBare = findRepositories && names.contains("HEAD") && names.contains("objects") && names.contains("refs");
        if (findRepositories && !relative.isEmpty() && (isBare || names.contains(".git"))) {
            m_repositories << relative;
        }
        for (const QByteArray &name : std::as_const(names)) {
            readEntry(path + '/' + name, relative.isEmpty() ? name : relative + '/' + name, findRepositories && !isBare && name != ".git");
        }
    }

    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    QList<QByteArray> m_repositories;
    QString m_error;
};

/// Reads the contents in the background, because there can be a great many files. Calls @p done later in the main thread.
void readContents(const QByteArray &folder, const QByteArray &gitDirectory, Repository::Callback<WorktreeContents> done)
{
    QThreadPool::globalInstance()->start([folder, gitDirectory, done = std::move(done)]() mutable {
        const auto result = ContentsReader().read(folder, gitDirectory);
        // Moved, because what it holds must not be destroyed in this thread.
        QMetaObject::invokeMethod(
            qApp,
            [result, done = std::move(done)] {
                done(result);
            },
            Qt::QueuedConnection);
    });
}

QByteArray withoutFinalNewline(QByteArray output)
{
    if (output.endsWith('\n')) {
        output.chop(1);
    }
    return output;
}

QList<QByteArray> splitPaths(const QByteArray &output)
{
    QList<QByteArray> paths = output.split('\0');
    paths.removeAll(QByteArray());
    return paths;
}

/// Reads "git ls-files -v --stage -z": a letter, then the mode, id and stage, then a tab and the path.
void readIndex(WorktreeRemoval &removal, const QByteArray &output)
{
    const QList<QByteArray> entries = splitPaths(output);
    for (const QByteArray &entry : entries) {
        const QByteArray path = entry.sliced(entry.indexOf('\t') + 1);
        removal.hasSubmodules = removal.hasSubmodules || entry.sliced(1).startsWith(" 160000 ");
        // S is for skip-worktree, and any small letter for assume-unchanged. A sparse checkout leaves such files out.
        if ((entry.front() == 'S' || QChar::isLower(uint(uchar(entry.front())))) && exists(removal.worktree.path + '/' + path)) {
            removal.uncheckedFiles << path;
        }
    }
}

bool haveSameIds(const QList<Commit> &one, const QList<Commit> &other)
{
    return std::ranges::equal(one, other, {}, &Commit::id, &Commit::id);
}

/// Removes the entries one by one, up to the first that fails.
void removeEntries(const GitRunner &git, const QList<Worktree> &missing, const Repository::Callback<void> &done)
{
    if (missing.isEmpty()) {
        done({});
        return;
    }
    const QByteArray path = missing.first().path;
    // "git worktree prune" can't be told which entries to remove, and "remove" also deletes a folder that is back by now.
    // But before it does, it runs "git status", which fails with this setting. It is only skipped if there is no folder.
    const GitArguments arguments{"-c", "status.showUntrackedFiles=only-if-missing", "-c", "core.ignoreCase=false", "worktree", "remove", "--", path};
    git.runChange(arguments, [git, missing, path, done](const GitResult &result) {
        if (result.ok()) {
            removeEntries(git, missing.sliced(1), done);
        } else if (exists(path)) {
            done(std::unexpected(problem(i18n("The folder %1 exists again, so it was kept.", pathText(path)))));
        } else {
            done(std::unexpected(result.error));
        }
    });
}
}

Request Repository::loadWorktreeRemoval(const Worktree &worktree, Callback<WorktreeRemoval> done) const
{
    const auto request = GitRunner::newRequest();
    // The path may not be valid UTF-8, so Git changes to the folder itself.
    const auto run = [weak = std::weak_ptr(request), git = m_git, path = worktree.path, done](const GitArguments &arguments,
                                                                                            const std::function<void(const QByteArray &)> &then) {
        git.run(weak.lock(), GitArguments{"-C", path} + arguments, [done, then](const GitResult &result) {
            if (result.ok()) {
                then(result.output);
            } else {
                done(std::unexpected(result.error));
            }
        });
    };
    const auto removal = std::make_shared<WorktreeRemoval>(WorktreeRemoval{.worktree = worktree});

    const auto readOperation = [run, removal, done] {
        const GitArguments readRefs{"for-each-ref", "--include-root-refs", "--format=%(refname)", "CHERRY_PICK_HEAD", "REVERT_HEAD", "MERGE_AUTOSTASH"};
        run(readRefs, [removal, done](const QByteArray &refs) {
            const auto existsAny = [&removal](const QList<QByteArray> &names) {
                return std::ranges::any_of(names, [&removal](const QByteArray &name) {
                    return exists(removal->gitDirectory + '/' + name);
                });
            };
            removal->isOperationUnfinished = !refs.isEmpty() || existsAny({"MERGE_HEAD", "rebase-merge", "rebase-apply", "sequencer", "BISECT_LOG"});
            removal->hasChangesSetAside = refs.contains("MERGE_AUTOSTASH") || existsAny({"MERGE_AUTOSTASH", "rebase-merge/autostash", "rebase-apply/autostash"});
            done(*removal);
        });
    };
    const auto readFiles = [run, removal, readOperation] {
        run(statusCommand(), [=](const QByteArray &status) {
            removal->status = parseStatus(status);
            run({"ls-files", "-v", "--stage", "-z"}, [=](const QByteArray &index) {
                readIndex(*removal, index);
                run({"ls-files", "--others", "--ignored", "--exclude-standard", "--directory", "-z"}, [=](const QByteArray &ignored) {
                    removal->ignored = splitPaths(ignored);
                    readOperation();
                });
            });
        });
    };
    run({"rev-parse", "--path-format=absolute", "--git-common-dir"}, [=, weak = std::weak_ptr(request)](const QByteArray &output) {
        if (withoutFinalNewline(output).startsWith(QByteArray(worktree.path + '/'))) {
            done(std::unexpected(problem(i18n("The repository itself is stored inside this worktree’s folder."))));
            return;
        }
        run({"rev-parse", "--absolute-git-dir"}, [=](const QByteArray &output) {
            removal->gitDirectory = withoutFinalNewline(output);
            // This comes first. What changes after it is then noticed before anything is removed.
            readContents(worktree.path, removal->gitDirectory, [=](const std::expected<WorktreeContents, GitError> &contents) {
                if (weak.expired()) {
                    return;
                }
                if (!contents) {
                    done(std::unexpected(contents.error()));
                    return;
                }
                removal->contents = *contents;
                removal->hasSubmodules = exists(removal->gitDirectory + "/modules");
                readFiles();
            });
        });
    });
    return Request(request);
}

void Repository::unlessWorktreesChanged(const QList<Worktree> &worktrees, const QList<Commit> &lost, Callback<void> done, const std::function<void()> &then) const
{
    readWithinChange<QList<Worktree>>(
        [this](const auto &finished) {
            return loadWorktrees(finished);
        },
        [=, repository = *this](const std::expected<QList<Worktree>, GitError> &now) {
            if (!now) {
                done(std::unexpected(now.error()));
                return;
            }
            const bool isSame = std::ranges::all_of(worktrees, [&now](const Worktree &worktree) {
                return now->contains(worktree) && worktreesInside(worktree, *now).isEmpty();
            });
            if (!isSame) {
                done(std::unexpected(changedError()));
                return;
            }
            const QStringList detached = detachedCommits(worktrees);
            if (detached.isEmpty()) {
                then();
                return;
            }
            // The branch that kept them may be gone by now.
            readWithinChange<QList<Commit>>(
                [&](const auto &finished) {
                    return repository.loadCommitsOnNoRef(detached, finished);
                },
                [=](const std::expected<QList<Commit>, GitError> &lostNow) {
                    if (!lostNow) {
                        done(std::unexpected(lostNow.error()));
                    } else if (!haveSameIds(*lostNow, lost)) {
                        done(std::unexpected(changedError()));
                    } else {
                        then();
                    }
                });
        });
}

void Repository::removeWorktree(const WorktreeRemoval &removal, const QList<Commit> &lost, Callback<void> done) const
{
    const auto remove = [removal, done, repository = *this] {
        // Without this, Git could take another worktree for this one if their paths differ only in case.
        GitArguments arguments{"-c", "core.ignoreCase=false", "worktree", "remove"};
        if (removal.needsForce()) {
            // Given once, this doesn't remove a locked one.
            arguments << "--force";
        }
        repository.change(arguments << "--" << removal.worktree.path, done);
    };
    unlessWorktreesChanged({removal.worktree}, lost, done, [removal, done, remove, repository = *this] {
        readWithinChange<WorktreeRemoval>(
            [&](const auto &finished) {
                return repository.loadWorktreeRemoval(removal.worktree, finished);
            },
            [=](const std::expected<WorktreeRemoval, GitError> &now) {
                if (!now) {
                    done(std::unexpected(now.error()));
                    return;
                }
                if (*now != removal) {
                    done(std::unexpected(changedError()));
                    return;
                }
                // Git doesn't check anything when forced, so this has to be as late as possible.
                readContents(removal.worktree.path, removal.gitDirectory, [=](const std::expected<WorktreeContents, GitError> &contents) {
                    if (contents && *contents == removal.contents) {
                        remove();
                    } else {
                        done(std::unexpected(changedError()));
                    }
                });
            });
    });
}

void Repository::removeMissingWorktrees(const QList<Worktree> &missing, const QList<Commit> &lost, Callback<void> done) const
{
    unlessWorktreesChanged(missing, lost, done, [missing, done, git = m_git] {
        removeEntries(git, missing, done);
    });
}
