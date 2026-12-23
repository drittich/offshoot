#include "repository/diff.h"
#include "repository/repository.h"

#include <algorithm>
#include <tuple>
#include <utility>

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

/// Names exactly one file. A plain path would also match everything in a folder of that name, which is
/// what the file may have replaced or been replaced by.
GitArguments pathspecs(const ChangedFile &file)
{
    GitArguments arguments{"--", ":(top,literal)" + file.path};
    if (!file.oldPath.isEmpty()) {
        arguments << ":(top,literal)" + file.oldPath;
    }
    for (const QByteArray &path : {file.path, file.oldPath}) {
        const QByteArray folder = path + '/';
        // A file moved into or out of a folder of its own name needs that folder.
        if (!path.isEmpty() && !file.path.startsWith(folder) && !file.oldPath.startsWith(folder)) {
            arguments << ":(top,exclude,literal)" + folder;
        }
    }
    return arguments;
}

/// Reads "12,5" as the first line and the number of lines. Without a comma, there is one line.
std::pair<int, int> parseRange(QByteArrayView range)
{
    const qsizetype comma = range.indexOf(',');
    return comma < 0 ? std::pair(range.toInt(), 1) : std::pair(range.first(comma).toInt(), range.sliced(comma + 1).toInt());
}

FileDiff parsePatch(const QByteArray &patch)
{
    using Kind = DiffLine::Kind;
    FileDiff diff{.patch = patch, .lines = {}};
    int oldNumber = 0;
    int newNumber = 0;
    // How much of the current hunk is still to come. File contents can look like headers, so only this tells them apart.
    int oldLeft = 0;
    int newLeft = 0;
    for (qsizetype start = 0; start < patch.size();) {
        const qsizetype newline = patch.indexOf('\n', start);
        const qsizetype end = newline < 0 ? patch.size() : newline;
        const QByteArrayView text = QByteArrayView(patch).sliced(start, end - start);
        const char first = text.isEmpty() ? '\0' : text.front();
        DiffLine line{.start = start, .size = end - start};
        if (first == '\\') {
            line.kind = Kind::NoNewline;
        } else if (oldLeft > 0 || newLeft > 0) {
            line.kind = first == '+' ? Kind::Added : first == '-' ? Kind::Removed : Kind::Context;
            if (line.kind != Kind::Added) {
                line.oldNumber = oldNumber++;
                --oldLeft;
            }
            if (line.kind != Kind::Removed) {
                line.newNumber = newNumber++;
                --newLeft;
            }
            diff.addedLines += line.kind == Kind::Added;
            diff.removedLines += line.kind == Kind::Removed;
        } else if (text.startsWith("@@ -")) {
            line.kind = Kind::Hunk;
            const qsizetype plus = text.indexOf(" +");
            const qsizetype close = text.indexOf(" @@", plus);
            if (plus > 0 && close > 0) {
                std::tie(oldNumber, oldLeft) = parseRange(text.sliced(4, plus - 4));
                std::tie(newNumber, newLeft) = parseRange(text.sliced(plus + 2, close - plus - 2));
            }
        } else if (text.startsWith("Binary files ")) {
            diff.isBinary = true;
        }
        diff.lines.append(line);
        start = end + 1;
    }
    return diff;
}

/// Laying out a line takes the UI much longer than the same text on many lines.
constexpr qsizetype longestQuickLine = 50'000;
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

Request Repository::loadFileDiff(const Comparison &comparison, const ChangedFile &file, qsizetype sizeLimit, Callback<FileDiff> done) const
{
    const auto request = GitRunner::newRequest();
    const auto patch = std::make_shared<QByteArray>();
    const auto countLines = [weak = std::weak_ptr(request), git = m_git, comparison, file, done] {
        // Starting another command stops the one that was writing the patch.
        git.run(weak.lock(), diffTree(comparison, {"--numstat", "-z"}) + pathspecs(file), [done](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            const QList<QByteArray> fields = result.output.split('\t');
            done(FileDiff{.patch = {}, .lines = {}, .isTooLarge = true, .addedLines = fields.value(0).toInt(), .removedLines = fields.value(1).toInt()});
        });
    };
    m_git.run(
        request,
        diffTree(comparison, {"-p", "-U3", "--src-prefix=a/", "--dst-prefix=b/"}) + pathspecs(file),
        [patch, sizeLimit, done](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            const FileDiff diff = parsePatch(*patch);
            if (sizeLimit > 0 && std::ranges::any_of(diff.lines, [](const DiffLine &line) { return line.size > longestQuickLine; })) {
                done(FileDiff{.patch = {}, .lines = {}, .isTooLarge = true, .addedLines = diff.addedLines, .removedLines = diff.removedLines});
            } else {
                done(diff);
            }
        },
        [patch, sizeLimit, countLines](const QByteArray &chunk) {
            *patch += chunk;
            if (sizeLimit > 0 && patch->size() > sizeLimit) {
                countLines();
            }
        });
    return Request(request);
}
