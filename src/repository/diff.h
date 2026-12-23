#pragma once

#include "repository/revision.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <algorithm>

/// Two states of the repository, of which the second is described in terms of the first.
struct Comparison {
    /// Any two different states can be compared in either direction, except that no files at all can be here only, and
    /// compared only with a commit, or with the index if there are no commits yet.
    Revision from;
    Revision to;

    bool operator==(const Comparison &) const = default;

    /// Whether the result can be different the next time, because it involves uncommitted work.
    bool canChange() const
    {
        return from.isUncommitted() || to.isUncommitted();
    }
};

/// How to show a file's changes.
struct DiffOptions {
    /// Unchanged lines to show around each change.
    int contextLines = 3;
    /// Show all unchanged lines instead.
    bool entireFile = false;
    /// Leave out changes in spaces and tabs. Such a patch doesn't describe the whole change, so it can't be applied.
    bool ignoreWhitespace = false;

    bool operator==(const DiffOptions &) const = default;
};

/// A file that differs between the two sides of a comparison. Paths are the bytes Git gave.
struct ChangedFile {
    enum class Status {
        Added,
        Modified,
        Deleted,
        Renamed,
        /// Became another kind of file, such as a symbolic link.
        TypeChanged,
        /// Has merge conflicts that aren't resolved yet. Listed only when comparing the working directory with the
        /// index, whose side is then the current branch's version.
        Conflicted,
        /// Isn't in the index, nor ignored. It exists only on the working directory's side, whichever that is. Its modes
        /// and ids aren't known. If a commit has a file of that name, the comparison with it lists that one separately.
        Untracked,
    };

    Status status = Status::Modified;
    /// The path on the "to" side, or for a deleted file the one it had.
    QByteArray path;
    /// The path on the "from" side. Set only for a renamed file.
    QByteArray oldPath;
    /// Git's file modes, such as 0100644. Zero where the file doesn't exist.
    int oldMode = 0;
    int newMode = 0;
    /// Blob ids, or the commit for a submodule. Empty where Git doesn't know it, because the file is on disk.
    QByteArray oldId;
    QByteArray newId;
    /// The "from" side is the working directory.
    bool isFromDisk = false;

    bool operator==(const ChangedFile &) const = default;

    static constexpr int submoduleMode = 0160000;
};

/// Translates the letter that Git uses for a status.
ChangedFile::Status changedFileStatus(char letter);

/// One line of a patch. It holds the line's place in the patch rather than its text.
struct DiffLine {
    enum class Kind {
        /// Anything before the first hunk.
        Header,
        /// The "@@ … @@" line that starts a hunk.
        Hunk,
        Context,
        Added,
        Removed,
        /// "\ No newline at end of file", which is about the line above it.
        NoNewline,
    };

    Kind kind = Kind::Header;
    /// Where the line is in the patch: its first byte, and its size without the final newline.
    qsizetype start = 0;
    qsizetype size = 0;
    /// Line numbers in the two files, from 1. Zero where the line isn't in that file.
    int oldNumber = 0;
    int newNumber = 0;
};

/// What changed in one file.
struct FileDiff {
    /// The patch exactly as Git wrote it, in the file's own encoding and with its own line endings.
    QByteArray patch;
    /// Every line of the patch, in order and without gaps.
    QList<DiffLine> lines;

    /// Git considers the contents binary, so the patch has no hunks.
    bool isBinary = false;
    /// The patch was over the size limit, so it and its lines were left out. Only the counts below are set.
    bool isTooLarge = false;
    int addedLines = 0;
    int removedLines = 0;

    QByteArrayView lineBytes(const DiffLine &line) const
    {
        return QByteArrayView(patch).sliced(line.start, line.size);
    }

    /// Whether there are changed lines to show, rather than only a change of name, mode or kind.
    bool hasHunks() const
    {
        return std::ranges::contains(lines, DiffLine::Kind::Hunk, &DiffLine::kind);
    }
};
