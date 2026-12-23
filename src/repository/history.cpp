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

/// The arguments that choose where the history starts: branches, tags and HEAD.
GitArguments startingPoints(const Head &head, const HistoryFilter &filter)
{
    GitArguments arguments;
    switch (filter.branches) {
    case HistoryFilter::Branches::All:
        arguments << "--branches";
        if (filter.showsRemoteBranches) {
            arguments << "--remotes";
        }
        if (filter.showsTags) {
            arguments << "--tags";
        }
        break;
    case HistoryFilter::Branches::Current:
        if (head.commit.isEmpty()) {
            // Without any starting point, Git would use HEAD and fail because it has no commits.
            arguments << "--exclude=*" << "--branches";
        }
        break;
    case HistoryFilter::Branches::Matching: {
        const QStringList parts = filter.branchPattern.split(u' ', Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            const bool hasWildcard = part.contains(u'*') || part.contains(u'?') || part.contains(u'[');
            const QByteArray pattern = hasWildcard ? part.toUtf8() : '*' + part.toUtf8() + '*';
            arguments << "--branches=" + pattern;
            if (filter.showsRemoteBranches) {
                // The remote's name isn't part of the branch's.
                arguments << "--remotes=" + pattern << "--remotes=*/" + pattern;
            }
        }
        return arguments;
    }
    }
    if (!head.commit.isEmpty()) {
        arguments << head.commit.toLatin1();
    }
    return arguments;
}

/// Checks what Git can't, or would do differently: it has no filter for ids, and its dates are the
/// committer's while the history shows the author's.
bool matches(const Commit &commit, const HistoryFilter &filter)
{
    const QDate date = commit.authorDate.date();
    return commit.id.startsWith(filter.id, Qt::CaseInsensitive) && (!filter.since.isValid() || date >= filter.since)
        && (!filter.until.isValid() || date <= filter.until);
}
}

Request Repository::loadHistory(const Head &head, const HistoryFilter &filter, std::function<void(const QList<Commit> &)> commits, Callback<void> done) const
{
    // The user's configuration can add signatures to the output or change its encoding.
    GitArguments arguments{"log", "-z", historyFormat, "--topo-order", "--no-show-signature", "--no-color", "--encoding=UTF-8"};
    arguments << "--fixed-strings" << "--regexp-ignore-case";
    if (!filter.message.isEmpty()) {
        arguments << "--grep=" + filter.message.toUtf8();
    }
    if (!filter.author.isEmpty()) {
        arguments << "--author=" + filter.author.toUtf8();
    }
    if (!filter.path.isEmpty()) {
        // Otherwise a merge hides the side whose changes it didn't keep.
        arguments << "--full-history";
    }
    arguments << startingPoints(head, filter) << "--";
    if (!filter.path.isEmpty()) {
        arguments << ":(literal)" + filter.path;
    }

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
        [parser = HistoryParser(), filter, commits](const QByteArray &chunk) mutable {
            QList<Commit> batch = parser.add(chunk);
            batch.removeIf([&filter](const Commit &commit) {
                return !matches(commit, filter);
            });
            if (!batch.isEmpty()) {
                commits(batch);
            }
        });
    return Request(request);
}
