#include "repository/partialpatch.h"

#include <KLocalizedString>

#include <QSet>

#include <algorithm>
#include <optional>
#include <vector>

namespace
{
using Kind = DiffLine::Kind;

bool isChange(const DiffLine &line)
{
    return line.kind == Kind::Added || line.kind == Kind::Removed;
}

/// The lines above the first hunk. They include the ids of both versions' contents.
QByteArrayView header(const FileDiff &diff)
{
    const auto hunk = std::ranges::find(diff.lines, Kind::Hunk, &DiffLine::kind);
    return hunk == diff.lines.end() ? QByteArrayView(diff.patch) : QByteArrayView(diff.patch).first(hunk->start);
}

/// The value of a line of the header such as "new file mode 100644". Empty if there is no such line.
QByteArray headerValue(const FileDiff &diff, QByteArrayView name)
{
    for (const DiffLine &line : diff.lines) {
        if (line.kind != Kind::Header) {
            break;
        }
        if (const QByteArrayView text = diff.lineBytes(line); text.startsWith(name)) {
            return text.sliced(name.size()).toByteArray();
        }
    }
    return {};
}

QByteArray newFileMode(const FileDiff &diff)
{
    return headerValue(diff, "new file mode ");
}

QByteArray deletedFileMode(const FileDiff &diff)
{
    return headerValue(diff, "deleted file mode ");
}

/// Finds lines of the diff that was shown in the one of the entire file. Nothing if the two don't agree on every line.
std::optional<QSet<qsizetype>> findInEntireFile(const FileDiff &shown, const QList<int> &lines, const FileDiff &entire)
{
    const QSet<int> wanted(lines.begin(), lines.end());
    QSet<qsizetype> found;
    qsizetype next = 0;
    // Only unchanged lines may be missing from the diff that was shown.
    const auto isContext = [&entire](qsizetype line) {
        const Kind kind = entire.lines[line].kind;
        return kind == Kind::Header || kind == Kind::Hunk || kind == Kind::Context || (kind == Kind::NoNewline && entire.lines[line - 1].kind == Kind::Context);
    };
    for (int i = 0; i < shown.lines.size(); ++i) {
        const DiffLine &line = shown.lines[i];
        if (line.kind == Kind::Header || line.kind == Kind::Hunk) {
            continue;
        }
        const auto isSame = [&](const DiffLine &other) {
            return other.kind == line.kind && other.oldNumber == line.oldNumber && other.newNumber == line.newNumber
                && entire.lineBytes(other) == shown.lineBytes(line);
        };
        while (next < entire.lines.size() && !isSame(entire.lines[next])) {
            if (!isContext(next)) {
                return {};
            }
            ++next;
        }
        if (next == entire.lines.size()) {
            return {};
        }
        if (isChange(line) && wanted.contains(i)) {
            found.insert(next);
        }
        ++next;
    }
    for (; next < entire.lines.size(); ++next) {
        if (!isContext(next)) {
            return {};
        }
    }
    return found;
}

/// One line of the file's contents.
struct FileLine {
    Kind kind = Kind::Context;
    bool isSelected = false;
    /// Without the newline, but with a carriage return before it.
    QByteArrayView text;
    bool hasNewline = true;

    bool hasReturn() const
    {
        return text.endsWith('\r');
    }
    QByteArrayView textWithoutReturn() const
    {
        return hasReturn() ? text.chopped(1) : text;
    }
};

std::vector<FileLine> fileLines(const FileDiff &entire, const QSet<qsizetype> &selected)
{
    std::vector<FileLine> lines;
    for (qsizetype i = 0; i < entire.lines.size(); ++i) {
        const DiffLine &line = entire.lines[i];
        if (line.kind == Kind::NoNewline) {
            lines.back().hasNewline = false;
        } else if (isChange(line) || line.kind == Kind::Context) {
            lines.push_back({.kind = line.kind, .isSelected = selected.contains(i), .text = entire.lineBytes(line).sliced(1)});
        }
    }
    return lines;
}

/**
 * Sorts out changes around a last line that has no newline in one version, but is otherwise the same in the other.
 *
 * Git takes it for two different lines and puts all removed lines first. If only some of the changes are made, that
 * would put a line on the wrong side of it: discarding the removal of "c" from "b c" would give "c b". This moves the
 * two together, with each version's other lines before and after them.
 */
void alignLastLine(std::vector<FileLine> &lines)
{
    const auto isUnchanged = [](const FileLine &line) { return line.kind == Kind::Context; };
    const auto first = std::find_if(lines.rbegin(), lines.rend(), isUnchanged).base();
    const auto firstAdded = std::ranges::find(first, lines.end(), Kind::Added, &FileLine::kind);
    if (first == firstAdded || firstAdded == lines.end()) {
        return;
    }
    const FileLine lastRemoved = *(firstAdded - 1);
    const FileLine lastAdded = lines.back();
    if (lastRemoved.hasNewline == lastAdded.hasNewline) {
        return;
    }
    const auto isSameAs = [](const FileLine &line) {
        return [text = line.textWithoutReturn()](const FileLine &other) { return other.textWithoutReturn() == text; };
    };
    auto removed = firstAdded - 1;
    auto added = lines.end() - 1;
    if (lastRemoved.hasNewline) {
        removed = std::find_if(first, firstAdded, isSameAs(lastAdded));
        if (removed == firstAdded) {
            return;
        }
    } else {
        added = std::find_if(firstAdded, lines.end(), isSameAs(lastRemoved));
        if (added == lines.end()) {
            return;
        }
    }
    // One of these two moves nothing: "removed" is the last of the removed lines, or "added" the last of all.
    std::vector<FileLine> sorted(first, removed);
    sorted.insert(sorted.end(), firstAdded, added);
    sorted.push_back(*removed);
    sorted.push_back(*added);
    sorted.insert(sorted.end(), removed + 1, firstAdded);
    sorted.insert(sorted.end(), added + 1, lines.end());
    std::ranges::copy(sorted, first);
}

/// A path as Git reads it in a patch, whatever bytes it has.
QByteArray quoted(const QByteArray &path)
{
    QByteArray result = "\"";
    for (const char character : path) {
        const auto code = uchar(character);
        if (code < 0x20 || code >= 0x7f || character == '"' || character == '\\') {
            result += '\\' + QByteArray::number(code, 8).rightJustified(3, '0');
        } else {
            result += character;
        }
    }
    return result + '"';
}

QByteArray range(int lines)
{
    return (lines == 0 ? "0," : "1,") + QByteArray::number(lines);
}

void appendLine(QByteArray &patch, char prefix, QByteArrayView text, bool hasNewline)
{
    patch += prefix;
    patch += text;
    patch += hasNewline ? "\n" : "\n\\ No newline at end of file\n";
}
}

bool canChangeLines(const Comparison &comparison, const ChangedFile &file, const FileDiff &diff)
{
    const auto isTextFile = [](int mode) {
        constexpr int kind = 0170000;
        constexpr int regular = 0100000;
        return mode == 0 || (mode & kind) == regular;
    };
    // A file added with "git add --intent-to-add" can appear as renamed on disk. Then the index has nothing to compare it with.
    const bool isRenamedOnDisk = file.status == ChangedFile::Status::Renamed && comparison.to.kind == Revision::Kind::WorkingDirectory;
    // The modes of an untracked file are only in the patch.
    return file.status != ChangedFile::Status::Conflicted && !isRenamedOnDisk && diff.hasHunks() && isTextFile(file.oldMode) && isTextFile(file.newMode)
        && isTextFile(newFileMode(diff).toInt(nullptr, 8));
}

std::expected<QByteArray, QString> buildPartialPatch(const LineSelection &selection, const FileDiff &current, LineAction action)
{
    // The ids in the header tell whether anything in the file changed, even lines that weren't shown.
    if (header(selection.diff) != header(current)) {
        return std::unexpected(i18n("The file has changed since its diff was shown, so nothing was done. The diff is being read again."));
    }
    const std::optional<QSet<qsizetype>> selected = findInEntireFile(selection.diff, selection.lines, current);
    const bool isEntireFile = std::ranges::count(current.lines, Kind::Hunk, &DiffLine::kind) == 1;
    if (!selected || !isEntireFile) {
        // Git can match repeated lines differently if it shows no unchanged lines.
        return std::unexpected(i18n("Git now matches the lines of this file differently, so nothing was done. Show more context around the changes and try again."));
    }
    if (selected->isEmpty()) {
        return std::unexpected(i18n("No changed lines are selected."));
    }

    // The patch goes from the base, which is what there is now, to the result.
    const bool isForward = action == LineAction::Stage;
    std::vector<FileLine> lines = fileLines(current, *selected);
    alignLastLine(lines);
    const auto isInBase = [isForward](const FileLine &line) {
        return line.kind != (isForward ? Kind::Added : Kind::Removed);
    };
    const auto isInResult = [isInBase](const FileLine &line) {
        return line.kind == Kind::Context || isInBase(line) != line.isSelected;
    };

    QByteArray body;
    int baseLines = 0;
    int resultLines = 0;
    // From the end, to know what follows each line of the result.
    std::vector<QByteArray> parts;
    std::optional<bool> followingReturn;
    for (auto line = lines.rbegin(); line != lines.rend(); ++line) {
        QByteArray part;
        const bool inBase = isInBase(*line);
        const bool inResult = isInResult(*line);
        // A line without a newline can only be the last one.
        const bool needsNewline = inResult && !line->hasNewline && resultLines > 0;
        if (needsNewline) {
            // Its newline should look like the others in the file.
            const auto neighbour = std::find_if(line + 1, lines.rend(), [&](const FileLine &other) { return isInResult(other) && other.hasNewline; });
            const bool withReturn = followingReturn ? *followingReturn : neighbour != lines.rend() && neighbour->hasReturn();
            if (inBase) {
                appendLine(part, '-', line->text, false);
            }
            QByteArray text = line->text.toByteArray();
            if (withReturn && !line->hasReturn()) {
                text += '\r';
            }
            appendLine(part, '+', text, true);
        } else if (inBase || inResult) {
            appendLine(part, inBase && inResult ? ' ' : inBase ? '-' : '+', line->text, line->hasNewline);
        }
        baseLines += inBase;
        if (inResult) {
            ++resultLines;
            if (line->hasNewline) {
                followingReturn = line->hasReturn();
            }
        }
        parts.push_back(part);
    }
    for (auto part = parts.rbegin(); part != parts.rend(); ++part) {
        body += *part;
    }

    const QByteArray newMode = newFileMode(current);
    const QByteArray deletedMode = deletedFileMode(current);
    const QByteArray createMode = isForward ? newMode : deletedMode;
    // With only some of its lines gone, the file still exists.
    const bool isWhole = selected->size() == std::ranges::count_if(current.lines, isChange);
    const QByteArray deleteMode = !isWhole ? QByteArray() : isForward ? deletedMode : newMode;

    // Changes of the file's name or mode are left out, because they aren't lines.
    const QByteArray from = quoted("a/" + selection.file.path);
    const QByteArray to = quoted("b/" + selection.file.path);
    QByteArray patch = "diff --git " + from + ' ' + to + '\n';
    if (!createMode.isEmpty()) {
        patch += "new file mode " + createMode + '\n';
    } else if (!deleteMode.isEmpty()) {
        patch += "deleted file mode " + deleteMode + '\n';
    }
    patch += "--- " + (createMode.isEmpty() ? from : "/dev/null") + '\n';
    patch += "+++ " + (deleteMode.isEmpty() ? to : "/dev/null") + '\n';
    patch += "@@ -" + range(baseLines) + " +" + range(resultLines) + " @@\n";
    return patch + body;
}
