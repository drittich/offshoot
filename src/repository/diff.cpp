#include "repository/diff.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>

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

/// Whether Git can only make this comparison the other way round. It always puts the working directory last,
/// and the index after a commit.
bool isBackwards(const Comparison &comparison)
{
    using Kind = Revision::Kind;
    return comparison.from.kind == Kind::WorkingDirectory || (comparison.from.kind == Kind::Index && comparison.to.kind != Kind::WorkingDirectory);
}

Comparison reversed(const Comparison &comparison)
{
    return {.from = comparison.to, .to = comparison.from};
}

ChangedFile reversed(ChangedFile file)
{
    if (file.status == ChangedFile::Status::Added) {
        file.status = ChangedFile::Status::Deleted;
    } else if (file.status == ChangedFile::Status::Deleted) {
        file.status = ChangedFile::Status::Added;
    }
    if (!file.oldPath.isEmpty()) {
        std::swap(file.oldPath, file.path);
    }
    std::swap(file.oldMode, file.newMode);
    std::swap(file.oldId, file.newId);
    file.isFromDisk = true;
    return file;
}

/// Names the sides of a comparison that involves uncommitted work, for "git diff" and "git difftool".
GitArguments uncommittedSides(const Comparison &asked)
{
    const Comparison comparison = isBackwards(asked) ? reversed(asked) : asked;
    GitArguments arguments;
    if (isBackwards(asked)) {
        arguments << "-R";
    }
    if (comparison.to.kind == Revision::Kind::Index) {
        arguments << "--cached";
    }
    if (comparison.from.kind == Revision::Kind::Commit) {
        arguments << comparison.from.commit.toLatin1();
    } // Otherwise it is the index or, before the first commit, nothing. Git assumes both by itself.
    return arguments;
}

/// Names the two trees of a comparison between commits.
GitArguments committedSides(const Comparison &comparison)
{
    const QByteArray from = comparison.from.commit.toLatin1();
    const QByteArray to = comparison.to.commit.toLatin1();
    return {from.isEmpty() ? emptyTree(to.size()) : from, to.isEmpty() ? emptyTree(from.size()) : to};
}

/// Compares two trees with none of the user's settings that would change the output.
GitArguments diffTree(const Comparison &comparison, const GitArguments &options)
{
    GitArguments arguments{"-c", "diff.suppressBlankEmpty=false", "diff-tree", "-r", "-M", "--no-ext-diff", "--no-textconv", "--no-color"};
    arguments << "--submodule=short" << "--ignore-submodules=none" << options;
    return arguments + committedSides(comparison);
}

/// Compares with the index or the working directory. Unlike the plumbing commands, "git diff" doesn't take a file
/// for changed only because it was touched, but it follows more of the user's settings.
GitArguments diffUncommitted(const Comparison &comparison, const GitArguments &options)
{
    GitArguments arguments{"-c", "diff.suppressBlankEmpty=false", "-c", "diff.autoRefreshIndex=true", "diff", "-M", "--no-ext-diff", "--no-textconv"};
    arguments << "--no-color" << "--no-relative" << "--inter-hunk-context=0" << "--submodule=short" << "--ignore-submodules=none" << options;
    if (isBackwards(comparison)) {
        arguments << "--src-prefix=b/" << "--dst-prefix=a/"; // Turning the comparison round swaps the prefixes too.
    }
    return arguments + uncommittedSides(comparison);
}

GitArguments diffCommand(const Comparison &comparison, const GitArguments &options)
{
    return comparison.canChange() ? diffUncommitted(comparison, options) : diffTree(comparison, options);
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
        // Git gives zeros as the id of a file that it hasn't read.
        if (file.oldMode != 0 && file.oldId.count('0') == file.oldId.size()) {
            file.oldId.clear();
        }
        if (file.newMode != 0 && file.newId.count('0') == file.newId.size()) {
            file.newId.clear();
        }
        if (description[4] == "U") {
            ++i; // A conflict isn't staged. In a comparison with the working directory, the file is listed again.
            continue;
        }
        file.status = changedFileStatus(description[4].front());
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
    if (file.oldMode == ChangedFile::submoduleMode || file.newMode == ChangedFile::submoduleMode) {
        return arguments; // To Git a submodule is such a folder itself, so leaving that out would leave out everything.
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

/// More lines of context than any file has.
constexpr int everyLine = 1'000'000'000;

/// Names an untracked file and nothing, for "--no-index".
GitArguments untrackedSides(const ChangedFile &file)
{
    // A file called "-" would mean standard input.
    const QByteArray path = file.path == "-" ? QByteArrayLiteral("./-") : file.path;
    const QByteArray nothing = "/dev/null";
    return file.isFromDisk ? GitArguments{"--", path, nothing} : GitArguments{"--", nothing, path};
}

/// The command that writes the diff of one file, in the format that @p options choose.
GitArguments fileDiffCommand(const Comparison &comparison, const ChangedFile &file, GitArguments options)
{
    if (file.status == ChangedFile::Status::Untracked) {
        return diffUncommitted({}, options << "--no-index") + untrackedSides(file);
    }
    if (file.status == ChangedFile::Status::Conflicted) {
        options << "--ours"; // Otherwise the patch compares three versions at once.
    }
    return diffCommand(comparison, options) + pathspecs(file);
}

/// With --no-index, Git reports a difference as exit code 1.
bool diffSucceeded(const GitResult &result, const ChangedFile &file)
{
    return result.ok() || (file.status == ChangedFile::Status::Untracked && result.exitCode == 1);
}
}

ChangedFile::Status changedFileStatus(char letter)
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

Request Repository::loadChanges(const Comparison &comparison, Callback<QList<ChangedFile>> done) const
{
    const Comparison forwards = isBackwards(comparison) ? reversed(comparison) : comparison;
    const bool fromDisk = comparison.from.kind == Revision::Kind::WorkingDirectory;
    if (forwards.from.kind == Revision::Kind::Index) {
        // Only this lists conflicts and untracked files too.
        return loadStatus([done, fromDisk](const std::expected<WorkingTreeStatus, GitError> &status) {
            done(status.transform([fromDisk](const WorkingTreeStatus &status) {
                QList<ChangedFile> files = status.unstaged;
                if (fromDisk) {
                    std::ranges::transform(files, files.begin(), [](const ChangedFile &file) {
                        return reversed(file);
                    });
                }
                return files;
            }));
        });
    }
    const auto request = GitRunner::newRequest();
    const auto listUntracked = [weak = std::weak_ptr(request), git = m_git, fromDisk, done](const QList<ChangedFile> &changed) {
        git.run(weak.lock(), {"ls-files", "--others", "--exclude-standard", "-z"}, [=](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            QList<ChangedFile> files = changed;
            for (const QByteArray &path : result.output.split('\0')) {
                if (!path.isEmpty()) {
                    files.append({.status = ChangedFile::Status::Untracked, .path = path, .oldPath = {}, .oldId = {}, .newId = {}, .isFromDisk = fromDisk});
                }
            }
            done(files);
        });
    };
    const bool hasUntracked = forwards.to.kind == Revision::Kind::WorkingDirectory;
    m_git.run(request, diffCommand(comparison, {"--raw", "--no-abbrev", "-z"}), [=](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        QList<ChangedFile> files = parseRaw(result.output);
        for (ChangedFile &file : files) {
            file.isFromDisk = fromDisk;
        }
        if (hasUntracked) {
            listUntracked(files);
        } else {
            done(files);
        }
    });
    return Request(request);
}

Request Repository::loadFileDiff(const Comparison &comparison, const ChangedFile &file, const DiffOptions &options, qsizetype sizeLimit, Callback<FileDiff> done) const
{
    const auto request = GitRunner::newRequest();
    const auto patch = std::make_shared<QByteArray>();
    const GitArguments whitespace = options.ignoreWhitespace ? GitArguments{"--ignore-all-space"} : GitArguments();
    const auto countLines = [weak = std::weak_ptr(request), git = m_git, comparison, file, whitespace, done] {
        // Starting another command stops the one that was writing the patch.
        git.run(weak.lock(), fileDiffCommand(comparison, file, GitArguments{"--numstat", "-z"} + whitespace), [done, file](const GitResult &result) {
            if (!diffSucceeded(result, file)) {
                done(std::unexpected(result.error));
                return;
            }
            QByteArray counts = result.output;
            if (file.status == ChangedFile::Status::Conflicted) {
                counts.remove(0, counts.indexOf('\0') + 1); // The conflict itself is counted first, as nothing.
            }
            const QList<QByteArray> fields = counts.split('\t');
            done(FileDiff{.patch = {}, .lines = {}, .isTooLarge = true, .addedLines = fields.value(0).toInt(), .removedLines = fields.value(1).toInt()});
        });
    };
    const QByteArray context = "-U" + QByteArray::number(options.entireFile ? everyLine : options.contextLines);
    m_git.run(
        request,
        fileDiffCommand(comparison, file, GitArguments{"-p", context, "--src-prefix=a/", "--dst-prefix=b/"} + whitespace),
        [patch, sizeLimit, done, file, root = m_root](const GitResult &result) {
            if (patch->isEmpty() && file.status == ChangedFile::Status::Untracked && QFileInfo(root + u'/' + QFile::decodeName(file.path)).isDir()) {
                done(FileDiff{}); // Git can't compare a repository or a link to a folder with nothing.
                return;
            }
            if (!diffSucceeded(result, file) || (patch->isEmpty() && result.exitCode == 1)) {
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

namespace
{
GitArguments difftoolCommand(const Comparison &comparison, const ChangedFile &file)
{
    // Without the user's trust in it, Git would say nothing about the tool's exit code. See isToolFailure().
    GitArguments arguments{"-c", "diff.autoRefreshIndex=true", "difftool", "--gui", "--no-prompt", "--trust-exit-code", "--ext-diff", "-M"};
    arguments << "--no-relative" << "--submodule=short" << "--ignore-submodules=none";
    if (file.status == ChangedFile::Status::Untracked) {
        return arguments << "--no-index" << untrackedSides(file);
    }
    if (file.status == ChangedFile::Status::Conflicted) {
        arguments << "--ours";
    }
    return arguments << (comparison.canChange() ? uncommittedSides(comparison) : committedSides(comparison)) << pathspecs(file);
}

/// Tells a tool that didn't work from one whose exit code only says that the files differ. The latter has nothing to
/// explain, so the only output is Git's line about it, which ends with a file name. A tool that ran for a while did open.
bool isToolFailure(const GitResult &result, const ChangedFile &file, const QElapsedTimer &sinceStart)
{
    constexpr qint64 startingTime = 10'000;
    if (diffSucceeded(result, file) || sinceStart.hasExpired(startingTime)) {
        return false;
    }
    const QString &output = result.error.output;
    const bool isOnlyExitCode = !output.contains(QLatin1Char('\n'))
        && std::ranges::any_of(QList<QByteArray>{file.path, file.oldPath, "/dev/null"}, [&output](const QByteArray &name) {
               return !name.isEmpty() && output.endsWith(QString::fromUtf8(name));
           });
    return !isOnlyExitCode;
}
}

void Repository::openDifftool(const Comparison &comparison, const ChangedFile &file, Callback<void> done) const
{
    // Without one, Git would open whichever tool it finds, even one that needs a terminal.
    m_git.runTool({"config", "--get-regexp", "^(diff|merge)\\.(gui)?tool$"}, [git = m_git, comparison, file, done](const GitResult &configured) {
        if (!configured.ok()) {
            done(std::unexpected(configured.exitCode == 1 ? GitError{{}, i18n("No difftool is configured in Git. Set diff.tool in its configuration to choose one.")}
                                                          : configured.error));
            return;
        }
        QElapsedTimer sinceStart;
        sinceStart.start();
        git.runTool(difftoolCommand(comparison, file), [file, sinceStart, done](const GitResult &result) {
            if (isToolFailure(result, file, sinceStart)) {
                done(std::unexpected(result.error));
            } else {
                done({});
            }
        });
    });
}
