#include "repository/repository.h"

#include <QFile>
#include <QFileInfo>

Request Repository::loadBlob(const QByteArray &id, qsizetype sizeLimit, Callback<std::optional<QByteArray>> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"cat-file", "-s", id}, [weak = std::weak_ptr(request), git = m_git, id, sizeLimit, done](const GitResult &size) {
        if (!size.ok()) {
            done(std::unexpected(size.error));
        } else if (size.output.trimmed().toLongLong() > sizeLimit) {
            done(std::nullopt);
        } else {
            git.run(weak.lock(), {"cat-file", "blob", id}, [done](const GitResult &contents) {
                if (contents.ok()) {
                    done(contents.output);
                } else {
                    done(std::unexpected(contents.error));
                }
            });
        }
    });
    return Request(request);
}

std::optional<QByteArray> Repository::readWorkingFile(const QByteArray &path, qsizetype sizeLimit) const
{
    QFile file(m_root + QLatin1Char('/') + QFile::decodeName(path));
    if (!QFileInfo(file).isFile() || file.size() > sizeLimit || !file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}
