#include "repository/storedfile.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <memory>

std::optional<StoredFile> storedFile(const ChangedFile &file)
{
    const bool isDeleted = file.status == ChangedFile::Status::Deleted;
    const int mode = isDeleted ? file.oldMode : file.newMode;
    const QByteArray id = isDeleted ? file.oldId : file.newId;
    constexpr int kindMask = 0170000;
    constexpr int regularFile = 0100000;
    if ((mode & kindMask) != regularFile || id.isEmpty()) {
        return {};
    }
    return StoredFile{file.path, id};
}

std::optional<StoredFile> storedFile(const TreeFile &file)
{
    if (file.kind != TreeFile::Kind::File) {
        return {};
    }
    return StoredFile{file.path, file.id};
}

QString Repository::workingFile(const QByteArray &path) const
{
    if (!m_hasWorkTree || path.isEmpty()) {
        return {};
    }
    const QString file = m_root + QLatin1Char('/') + QFile::decodeName(path);
    return QFileInfo(file).isFile() ? file : QString();
}

Request Repository::saveVersion(const StoredFile &file, const QString &destination, Callback<void> done) const
{
    const auto request = GitRunner::newRequest();
    // It replaces an existing file only once everything has been written.
    const auto target = std::make_shared<QSaveFile>(destination);
    const bool isOpen = target->open(QIODevice::WriteOnly);
    const auto writeError = [target] {
        return std::unexpected(GitError{{}, i18n("The file could not be written: %1", target->errorString())});
    };
    // Filters convert line endings, for example, or get the contents of a file that Git LFS manages.
    m_git.run(
        request,
        {"cat-file", "--filters", "--path=" + file.path, file.id},
        [target, isOpen, writeError, done](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
            } else if (!isOpen || !target->commit()) {
                done(writeError());
            } else {
                done({});
            }
        },
        [target, isOpen](const QByteArray &chunk) {
            if (isOpen) {
                target->write(chunk); // commit() fails if this did.
            }
        });
    return Request(request);
}
