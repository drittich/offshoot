#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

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
