#pragma once

#include "repository/filehistory.h"
#include "repository/revision.h"

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>

#include <optional>

/// A file in a commit or in the working directory. The path is the bytes Git gave.
struct BlamedFile {
    Revision revision;
    QByteArray path;

    bool operator==(const BlamedFile &) const = default;
};

/// What to look past when finding out who wrote a line.
struct BlameOptions {
    /// Changes of only spaces and tabs.
    bool ignoreWhitespace = true;
    /// Moves and copies within the file.
    bool detectMoved = false;
    /// The same, and also copies from other files changed in the same commit. Slower.
    bool detectCopied = false;

    bool operator==(const BlameOptions &) const = default;
};

/// Who last changed each line of a file.
struct Blame {
    struct Commit {
        QString shortId;
        QString author;
        QDateTime authorDate;
        /// The whole message, without trailing newlines.
        QString message;
    };

    /// Where some of the lines come from.
    struct Origin {
        /// The commit that wrote them, or empty if they aren't committed yet.
        QString commit;
        /// The path that commit has them in.
        QByteArray path;
        /// The file as it was before that commit, perhaps under another name. Nothing if there was none.
        std::optional<FileRevision> previous;
    };

    struct Line {
        /// A position in origins.
        int origin = 0;
        /// The line's number in the file of its origin.
        int number = 0;
    };

    /// The file, with a newline after every line.
    QByteArray contents;
    QList<Line> lines;
    QList<Origin> origins;
    /// Every commit among the origins, by its full id.
    QHash<QString, Commit> commits;
};
