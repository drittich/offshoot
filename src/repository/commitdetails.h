#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

struct Person {
    QString name;
    QString email;

    bool operator==(const Person &) const = default;
};

/// What the history list leaves out about a commit.
struct CommitDetails {
    Person author;
    QDateTime authorDate;
    Person committer;
    QDateTime commitDate;
    /// The whole message, without trailing newlines.
    QString message;
};

/// The refs a commit can be reached from, as short names in Git's order.
struct ContainingRefs {
    /// Local branches, then remote ones.
    QStringList branches;
    QStringList tags;
};

/// The tag a commit derives from.
struct NearestTag {
    /// Empty when no tag can be reached from the commit.
    QString name;
    /// How many commits have been added since the tag.
    int distance = 0;
};
