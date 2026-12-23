#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <algorithm>

/// Two states of the repository, of which the second is described in terms of the first.
struct Comparison {
    /// Full commit ids. An empty one stands for a state without any files, such as before the first commit.
    QString from;
    QString to;

    bool operator==(const Comparison &) const = default;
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
    };

    Status status = Status::Modified;
    /// The path on the "to" side, or for a deleted file the one it had.
    QByteArray path;
    /// The path on the "from" side. Set only for a renamed file.
    QByteArray oldPath;
    /// Git's file modes, such as 0100644. Zero where the file doesn't exist.
    int oldMode = 0;
    int newMode = 0;
    /// Blob ids, or the commit for a submodule.
    QByteArray oldId;
    QByteArray newId;

    bool operator==(const ChangedFile &) const = default;

    static constexpr int submoduleMode = 0160000;
};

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
