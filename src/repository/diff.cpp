#include "repository/diff.h"
#include "repository/repository.h"

namespace
{
/// The tree with no files in it, whose id Git knows even if the repository doesn't contain it.
QByteArray emptyTree(qsizetype idLength)
{
    return idLength == 64 ? QByteArrayLiteral("6ef19b41225c5369f1c104d45d8d85efa9b057b53b14b4b9b939dd74decc5321")
                          : QByteArrayLiteral("4b825dc642cb6eb9a060e54bf8d69288fbee4904");
}

/// Compares two trees with none of the user's settings that would change the output.
GitArguments diffTree(const Comparison &comparison, const GitArguments &options)
{
    const QByteArray from = comparison.from.toLatin1();
    const QByteArray to = comparison.to.toLatin1();
    GitArguments arguments{"-c", "diff.suppressBlankEmpty=false", "diff-tree", "-r", "-M", "--no-ext-diff", "--no-textconv", "--no-color"};
    arguments << "--submodule=short" << "--ignore-submodules=none" << options;
    arguments << (from.isEmpty() ? emptyTree(to.size()) : from) << (to.isEmpty() ? emptyTree(from.size()) : to);
    return arguments;
}

ChangedFile::Status statusFor(char letter)
{
    switch (letter) {
    case 'A':
        return ChangedFile::Status::Added;
    case 'D':
        return ChangedFile::Status::Deleted;
    case 'R':
        return ChangedFile::Status::Renamed;
    case 'T':
        return ChangedFile::Status::TypeChanged;
    default:
        return ChangedFile::Status::Modified;
    }
}

/// Reads the output of --raw -z: ":<old mode> <new mode> <old id> <new id> <status>", then one path or two.
QList<ChangedFile> parseRaw(const QByteArray &output)
{
    QList<ChangedFile> files;
    const QList<QByteArray> fields = output.split('\0');
    for (qsizetype i = 0; i + 1 < fields.size();) {
        const QList<QByteArray> description = fields[i++].mid(1).split(' ');
        if (description.size() != 5 || description[4].isEmpty()) {
            break;
        }
        ChangedFile file;
        file.oldMode = description[0].toInt(nullptr, 8);
        file.newMode = description[1].toInt(nullptr, 8);
        file.oldId = description[2];
        file.newId = description[3];
        file.status = statusFor(description[4].front());
        if (file.status == ChangedFile::Status::Renamed) {
            file.oldPath = fields[i++];
        }
        file.path = fields.value(i++);
        files.append(file);
    }
    return files;
}
}

Request Repository::loadChanges(const Comparison &comparison, Callback<QList<ChangedFile>> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, diffTree(comparison, {"--raw", "--no-abbrev", "-z"}), [done](const GitResult &result) {
        if (result.ok()) {
            done(parseRaw(result.output));
        } else {
            done(std::unexpected(result.error));
        }
    });
    return Request(request);
}
