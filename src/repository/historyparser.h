#pragma once

#include "repository/commit.h"

#include <QByteArray>
#include <QList>

/// The fields of one commit, each followed by a NUL (-z supplies the last one).
/// The body is cut to almost nothing because only its presence matters.
inline constexpr char historyFormat[] = "--format=%H%x00%h%x00%s%x00%aN%x00%at%x00%P%x00%<(1,trunc)%b";
inline constexpr int historyFieldCount = 7;

/// Splits a stream of NUL-terminated fields into commits, whatever chunks it arrives in.
class HistoryParser
{
public:
    QList<Commit> add(const QByteArray &chunk)
    {
        m_pending += chunk;
        QList<Commit> commits;
        qsizetype consumed = 0;
        qsizetype searchFrom = 0;
        QList<QByteArrayView> fields;
        while (true) {
            const qsizetype end = m_pending.indexOf('\0', searchFrom);
            if (end < 0) {
                break;
            }
            fields.append(QByteArrayView(m_pending).sliced(searchFrom, end - searchFrom));
            searchFrom = end + 1;
            if (fields.size() == historyFieldCount) {
                commits.append(Commit{
                    .id = QString::fromLatin1(fields[0]),
                    .shortId = QString::fromLatin1(fields[1]),
                    .subject = QString::fromUtf8(fields[2]),
                    .author = QString::fromUtf8(fields[3]),
                    .authorDate = QDateTime::fromSecsSinceEpoch(fields[4].toLongLong()),
                    .parents = QString::fromLatin1(fields[5]).split(u' ', Qt::SkipEmptyParts),
                    .hasBody = !fields[6].trimmed().isEmpty(),
                });
                fields.clear();
                consumed = searchFrom;
            }
        }
        m_pending.remove(0, consumed);
        return commits;
    }

private:
    QByteArray m_pending;
};
