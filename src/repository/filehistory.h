#pragma once

#include "repository/commit.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>

/// A file as one commit has it, or as a commit that deleted it had it before. The path is the bytes Git gave.
struct FileRevision {
    QString commit;
    QByteArray path;
};

/// The commits that changed one file.
struct FileHistory {
    /// Children before parents. A commit keeps its real parents, even those that aren't in the list.
    QList<Commit> commits;
    /// The file's path in each of these commits. For one that deleted the file, the path it had.
    QHash<QString, QByteArray> paths;
    /// The last commit that changed the file up to the revision asked for, or empty if there is none.
    QString latestChange;
    /// The file's path in HEAD, or empty if the history doesn't include HEAD. If HEAD doesn't have the file, the last path it had.
    QByteArray pathAtHead;
};
