#include "repository/reset.h"
#include "repository/confirmedfiles.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QSet>

#include <algorithm>
#include <set>

namespace
{
/// What a commit has and the index doesn't.
struct MissingPaths {
    /// Sorted, to find what is inside a folder.
    std::set<QByteArray> all;
    /// Those that are submodules, which are only folders to Git here.
    QSet<QByteArray> submodules;
};

/// Reads the output of "git diff-index --raw -z": the modes, ids and status, then the path as an entry of its own.
MissingPaths parseMissingPaths(const QByteArray &output)
{
    MissingPaths paths;
    const QList<QByteArray> entries = output.split('\0');
    for (qsizetype i = 0; i + 1 < entries.size(); i += 2) {
        paths.all.insert(entries[i + 1]);
        if (entries[i].startsWith(":160000 ")) {
            paths.submodules.insert(entries[i + 1]);
        }
    }
    return paths;
}

/// Whether writing the missing files replaces @p untracked, which ends with a slash if it is a repository itself.
bool isInTheWay(const QByteArray &untracked, const MissingPaths &missing)
{
    const bool isFolder = untracked.endsWith('/');
    const QByteArray path = isFolder ? untracked.chopped(1) : untracked;
    if (missing.all.contains(path)) {
        return !isFolder || !missing.submodules.contains(path);
    }
    // A folder has to take its place.
    const QByteArray folder = path + '/';
    if (const auto inside = missing.all.lower_bound(folder); inside != missing.all.end() && inside->startsWith(folder)) {
        return true;
    }
    // A file has to take the place of a folder it is in.
    for (qsizetype slash = path.indexOf('/'); slash >= 0; slash = path.indexOf('/', slash + 1)) {
        const QByteArray parent = path.first(slash);
        if (missing.all.contains(parent) && !missing.submodules.contains(parent)) {
            return true;
        }
    }
    return false;
}

/// Runs a read as one step of a change. Unlike in the UI, nothing can stop it halfway.
template<typename T>
void readForChange(const std::function<Request(Repository::Callback<T>)> &read, const Repository::Callback<void> &done, const std::function<void(const T &)> &then)
{
    const auto reading = std::make_shared<Request>();
    *reading = read([=](const std::expected<T, GitError> &result) {
        reading->cancel(); // It owns this callback, which owns it.
        if (result) {
            then(*result);
        } else {
            done(std::unexpected(result.error()));
        }
    });
}
}

QList<ChangedFile> discardedByReset(const WorkingTreeStatus &status)
{
    WorkingTreeStatus discarded = status;
    discarded.unstaged.removeIf([](const ChangedFile &file) {
        return file.oldMode == ChangedFile::submoduleMode && file.newMode == ChangedFile::submoduleMode;
    });
    return discarded.tracked();
}

Request Repository::loadUntrackedInTheWay(const QString &commit, Callback<QList<ChangedFile>> done) const
{
    const auto request = GitRunner::newRequest();
    const GitArguments missing{"diff-index", "--cached", "--raw", "--no-renames", "--diff-filter=D", "--ignore-submodules=none", "-z", commit.toLatin1(), "--"};
    m_git.run(request, missing, [weak = std::weak_ptr(request), git = m_git, done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        const MissingPaths paths = parseMissingPaths(result.output);
        if (paths.all.empty()) {
            done(QList<ChangedFile>());
            return;
        }
        // Without any exclusions, this lists ignored files too.
        git.run(weak.lock(), {"ls-files", "--others", "-z"}, [paths, done](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            QList<ChangedFile> files;
            const QList<QByteArray> untracked = result.output.split('\0');
            for (const QByteArray &path : untracked) {
                if (!path.isEmpty() && isInTheWay(path, paths)) {
                    files.append({.status = ChangedFile::Status::Untracked, .path = path, .oldPath = {}, .oldId = {}, .newId = {}});
                }
            }
            done(files);
        });
    });
    return Request(request);
}

void Repository::reset(ResetMode mode, const QString &commit, const Head &head, const QList<ChangedFile> &discarded, Callback<void> done) const
{
    const auto moveHead = [mode, commit, done, repository = *this] {
        const QByteArray option = mode == ResetMode::Soft ? "--soft" : mode == ResetMode::Mixed ? "--mixed" : "--hard";
        // With submodule.recurse set, a hard reset would discard changes inside submodules as well.
        repository.change({"reset", option, "--no-recurse-submodules", commit.toLatin1(), "--"}, done);
    };
    const auto checkFiles = [commit, discarded, done, moveHead, repository = *this] {
        readForChange<WorkingTreeStatus>(
            [=](const auto &read) {
                return repository.loadStatus(read);
            },
            done,
            [=](const WorkingTreeStatus &status) {
                readForChange<QList<ChangedFile>>(
                    [=](const auto &read) {
                        return repository.loadUntrackedInTheWay(commit, read);
                    },
                    done,
                    [=](const QList<ChangedFile> &inTheWay) {
                        if (const auto error = unconfirmedFilesError(discardedByReset(status) + inTheWay, discarded)) {
                            done(std::unexpected(*error));
                        } else {
                            moveHead();
                        }
                    });
            });
    };
    unlessOperationUnfinished(done, [=, repository = *this] {
        readForChange<Head>(
            [=](const auto &read) {
                return repository.loadHead(read);
            },
            done,
            [=](const Head &now) {
                if (now.commit != head.commit || now.branch != head.branch) {
                    done(std::unexpected(GitError{
                        .command = {},
                        .output = i18n("HEAD has changed since the dialog was shown, so nothing was reset."),
                    }));
                } else if (mode == ResetMode::Hard) {
                    checkFiles();
                } else {
                    moveHead();
                }
            });
    });
}
