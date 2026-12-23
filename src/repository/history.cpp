#include "repository/repository.h"

namespace
{
/// The fields of one commit, each followed by a NUL (-z supplies the last one).
/// The body is cut to almost nothing because only its presence matters.
constexpr char historyFormat[] = "--format=%H%x00%h%x00%s%x00%aN%x00%at%x00%P%x00%<(1,trunc)%b";
constexpr int historyFieldCount = 7;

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
}

Request Repository::loadHistory(const Head &head, std::function<void(const QList<Commit> &)> commits, Callback<void> done) const
{
    // The user's configuration can add signatures to the output or change its encoding.
    GitArguments arguments{"log", "-z", historyFormat, "--topo-order", "--no-show-signature", "--no-color", "--encoding=UTF-8"};
    arguments << "--branches" << "--remotes" << "--tags";
    if (!head.commit.isEmpty()) {
        arguments << head.commit.toLatin1();
    }
    arguments << "--";

    const auto request = GitRunner::newRequest();
    m_git.run(
        request,
        arguments,
        [done](const GitResult &result) {
            if (result.ok()) {
                done({});
            } else {
                done(std::unexpected(result.error));
            }
        },
        [parser = HistoryParser(), commits](const QByteArray &chunk) mutable {
            if (const QList<Commit> batch = parser.add(chunk); !batch.isEmpty()) {
                commits(batch);
            }
        });
    return Request(request);
}
