#include "repository/repository.h"

#include <QFile>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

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
    // Not by QString, which can't hold every name.
    const QByteArray name = QFile::encodeName(m_root) + '/' + path;
    const int descriptor = ::open(name.constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (descriptor < 0) {
        return {};
    }
    QFile file;
    if (!file.open(descriptor, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(descriptor);
        return {};
    }
    struct stat status;
    if (::fstat(descriptor, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size > sizeLimit) {
        return {};
    }
    return file.readAll();
}
