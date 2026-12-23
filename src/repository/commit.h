#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

/// The start of a commit's id, for display where Git's own short id isn't known.
inline QString shortCommitId(const QString &id)
{
    constexpr qsizetype length = 7;
    return id.first(qMin(length, id.size()));
}

struct Commit {
    QString id;
    QString shortId;
    QString subject;
    QString author;
    QDateTime authorDate;
    /// Full ids, first parent first. Empty for a root commit.
    QStringList parents;
    /// Whether the message goes on after the subject.
    bool hasBody = false;
};
