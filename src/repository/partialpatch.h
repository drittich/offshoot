#pragma once

#include "repository/diff.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <expected>

/// Some of the changed lines in a diff that the user was shown.
struct LineSelection {
    /// What the diff compares, and the file it is of.
    Comparison comparison;
    ChangedFile file;
    /// The diff as it was shown, with any amount of context but with all changes in whitespace.
    FileDiff diff;
    /// Positions in diff.lines. Those that aren't added or removed lines have no effect.
    QList<int> lines;
};

/// What to do with the selected lines.
enum class LineAction {
    /// Make these changes in the index too. The diff is from the index to the working directory.
    Stage,
    /// Undo these changes in the index. The diff is from HEAD to the index.
    Unstage,
    /// Undo these changes in the working directory. The diff is from the index to the working directory.
    Discard,
};

/// Whether some of the diff's lines can be staged, unstaged or discarded without the rest. Not so for anything but
/// ordinary text files, nor for conflicts.
bool canChangeLines(const Comparison &comparison, const ChangedFile &file, const FileDiff &diff);

/**
 * Builds a patch that does @p action to the selected lines and to nothing else. It holds the whole file, so that Git
 * can apply it only if all of the file is as it was.
 *
 * @p current is the same diff read again just now, showing the entire file. If it doesn't agree with the diff that was
 * shown, the result is an explanation for the user instead.
 */
std::expected<QByteArray, QString> buildPartialPatch(const LineSelection &selection, const FileDiff &current, LineAction action);
