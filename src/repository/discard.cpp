#include "repository/repository.h"

#include <KLocalizedString>

#include <QFile>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <optional>

#include <sys/stat.h>
#include <unistd.h>

namespace
{
using Status = ChangedFile::Status;

FileStamp stampOf(const QByteArray &path)
{
    struct stat info;
    if (::lstat(path.constData(), &info) != 0) {
        return {};
    }
    const auto nanoseconds = [](const timespec &time) {
        return qint64(time.tv_sec) * 1'000'000'000 + time.tv_nsec;
    };
    return {
        .device = info.st_dev,
        .inode = info.st_ino,
        .mode = info.st_mode,
        .size = info.st_size,
        .modified = nanoseconds(info.st_mtim),
        .changed = nanoseconds(info.st_ctim),
    };
}

/// The file's path for the system.
QByteArray pathIn(const QByteArray &root, const QByteArray &path)
{
    return root + '/' + path;
}

/// Whether the file isn't in the index, or only as an intention to add it, so that there is nothing to go back to.
bool isNew(const ChangedFile &file)
{
    return file.status == Status::Untracked || file.status == Status::Added || file.status == Status::Renamed;
}

GitError problem(const QString &text)
{
    return {.command = {}, .output = text};
}

/**
 * Finds what is in the way of a file that has to be written: a folder in its place, or something other than a folder
 * where one of its folders should be. Git would delete that, although nobody was asked about it.
 */
std::optional<QByteArray> findObstacle(const QByteArray &root, const QByteArray &path)
{
    struct stat info;
    for (qsizetype slash = path.indexOf('/'); slash >= 0; slash = path.indexOf('/', slash + 1)) {
        const QByteArray folder = path.first(slash);
        if (::lstat(pathIn(root, folder).constData(), &info) != 0) {
            return {};
        }
        if (!S_ISDIR(info.st_mode)) {
            return folder;
        }
    }
    const QByteArray file = pathIn(root, path);
    // This removes the folder if it is empty.
    if (::lstat(file.constData(), &info) == 0 && S_ISDIR(info.st_mode) && ::rmdir(file.constData()) != 0) {
        return path;
    }
    return {};
}

/// Deletes a file, and the folders that this leaves empty.
std::expected<void, GitError> deleteFile(const QByteArray &root, QByteArray path)
{
    if (::unlink(pathIn(root, path).constData()) != 0 && errno != ENOENT) {
        return std::unexpected(problem(i18n("%1 could not be deleted: %2", QString::fromUtf8(path), QString::fromLocal8Bit(std::strerror(errno)))));
    }
    for (qsizetype slash = path.lastIndexOf('/'); slash > 0; slash = path.lastIndexOf('/')) {
        path.truncate(slash);
        if (::rmdir(pathIn(root, path).constData()) != 0) {
            break;
        }
    }
    return {};
}
}

FileStamps Repository::stampFiles(const QList<ChangedFile> &files) const
{
    const QByteArray root = QFile::encodeName(m_root);
    FileStamps stamps;
    for (const ChangedFile &file : files) {
        for (const QByteArray &path : {file.path, file.oldPath}) {
            if (!path.isEmpty()) {
                stamps.insert(path, stampOf(pathIn(root, path)));
            }
        }
    }
    return stamps;
}

bool Repository::canDiscard(const ChangedFile &file)
{
    return file.status != Status::Conflicted && file.oldMode != ChangedFile::submoduleMode && file.newMode != ChangedFile::submoduleMode
        && !file.path.endsWith('/');
}

void Repository::discard(const QList<ChangedFile> &files, const FileStamps &stamps, Callback<void> done) const
{
    readWithinChange<WorkingTreeStatus>(
        [this](const Callback<WorkingTreeStatus> &finished) {
            return loadStatus(finished);
        },
        [repository = *this, files, stamps, done](const std::expected<WorkingTreeStatus, GitError> &status) {
            if (!status) {
                done(std::unexpected(status.error()));
                return;
            }
            const FileStamps current = repository.stampFiles(files);
            for (const ChangedFile &file : files) {
                const auto isSame = [&](const QByteArray &path) {
                    return path.isEmpty() || (stamps.contains(path) && stamps[path] == current[path]);
                };
                if (!canDiscard(file) || !status->unstaged.contains(file) || !isSame(file.path) || !isSame(file.oldPath)) {
                    done(std::unexpected(problem(i18n("%1 has changed since it was shown, so nothing was done. The changes are being read again.",
                                                      QString::fromUtf8(file.path)))));
                    return;
                }
            }
            repository.discardUnchecked(files, done);
        });
}

void Repository::discardUnchecked(const QList<ChangedFile> &files, Callback<void> done) const
{
    const QByteArray root = QFile::encodeName(m_root);
    QByteArray intended;
    QByteArray restored;
    // New files go first, because one of them may be where another has to be restored.
    for (const ChangedFile &file : files) {
        if (!isNew(file)) {
            continue;
        }
        if (const std::expected<void, GitError> result = deleteFile(root, file.path); !result) {
            done(result);
            return;
        }
        if (file.status != Status::Untracked) {
            intended += file.path + '\0';
        }
    }
    for (const ChangedFile &file : files) {
        const QByteArray &path = isNew(file) ? file.oldPath : file.path;
        if (path.isEmpty()) {
            continue;
        }
        if (const std::optional<QByteArray> obstacle = findObstacle(root, path)) {
            done(std::unexpected(problem(i18n("%1 can't be restored, because %2 is in its place. Move that away or discard it first.",
                                              QString::fromUtf8(path),
                                              QString::fromUtf8(*obstacle)))));
            return;
        }
        restored += path + '\0';
    }

    const auto restore = [repository = *this, restored, done](const std::expected<void, GitError> &result) {
        if (!result || restored.isEmpty()) {
            done(result);
        } else {
            repository.changeWithInput({"checkout-index", "--force", "--index", "-z", "--stdin"}, restored, done);
        }
    };
    if (intended.isEmpty()) {
        restore({});
    } else {
        changeWithInput({"update-index", "--force-remove", "-z", "--stdin"}, intended, restore);
    }
}
