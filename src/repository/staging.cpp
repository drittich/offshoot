#include "repository/repository.h"

#include <KLocalizedString>

#include <QFile>
#include <QTimer>

namespace
{
/// Every path the files have or had, each followed by a NUL.
QByteArray pathList(const QList<ChangedFile> &files)
{
    QByteArray paths;
    for (const ChangedFile &file : files) {
        for (QByteArray path : {file.oldPath, file.path}) {
            if (path.endsWith('/')) {
                path.chop(1); // A repository inside this one. Git lists it as a folder, but wouldn't take it as one.
            }
            if (!path.isEmpty()) {
                paths += path + '\0';
            }
        }
    }
    return paths;
}

/// A line for .gitignore that matches only this path.
QByteArray ignorePattern(const QByteArray &path)
{
    QByteArray pattern = "/"; // Not in other folders. It also takes any special meaning from the first character.
    for (const char character : path) {
        if (character == '\n' || character == '\r') {
            pattern += '?'; // A line can't contain these themselves.
            continue;
        }
        if (QByteArrayView("\\*?[ ").contains(character)) {
            pattern += '\\';
        }
        pattern += character;
    }
    return pattern;
}
}

void Repository::changePaths(const GitArguments &arguments, const QList<ChangedFile> &files, Callback<void> done) const
{
    m_git.runChange(
        arguments,
        [done](const GitResult &result) {
            if (result.ok()) {
                done({});
            } else {
                done(std::unexpected(result.error));
            }
        },
        pathList(files));
}

void Repository::stage(const QList<ChangedFile> &files, Callback<void> done) const
{
    // Unlike "git add", this takes exact paths. A file can replace a folder of the same name and the other way round.
    changePaths({"update-index", "--add", "--remove", "--replace", "-z", "--stdin"}, files, done);
}

void Repository::unstage(const QList<ChangedFile> &files, Callback<void> done) const
{
    // Without paths, this would reset everything and forget an unfinished merge.
    Q_ASSERT(!files.isEmpty());
    changePaths({"--literal-pathspecs", "reset", "--quiet", "--pathspec-from-file=-", "--pathspec-file-nul"}, files, done);
}

void Repository::ignore(const QList<ChangedFile> &files, Callback<void> done) const
{
    QByteArray patterns;
    for (const ChangedFile &file : files) {
        patterns += ignorePattern(file.path) + '\n';
    }
    QFile file(m_root + QStringLiteral("/.gitignore"));
    bool succeeded = file.open(QIODevice::ReadWrite);
    if (succeeded) {
        const qint64 size = file.size();
        if (size > 0 && file.seek(size - 1) && file.read(1) != "\n") {
            patterns.prepend('\n');
        }
        succeeded = file.seek(size) && file.write(patterns) == patterns.size() && file.flush();
    }
    std::expected<void, GitError> result;
    if (!succeeded) {
        result = std::unexpected(GitError{.command = {}, .output = i18n("%1 could not be written: %2", file.fileName(), file.errorString())});
    }
    // Like Git's own changes, this never finishes before it returns.
    QTimer::singleShot(0, [done, result] {
        done(result);
    });
}
