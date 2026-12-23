#pragma once

#include <QDateTime>
#include <QString>

struct Commit {
    QString id;
    QString shortId;
    QString subject;
    QString author;
    QDateTime authorDate;
};
