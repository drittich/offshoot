#include "repository/historyparser.h"
#include "repository/repository.h"

namespace
{
/// The arguments that choose where the history starts: branches, tags, HEAD and the other worktrees' HEADs.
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
        // Another worktree's detached HEAD can be the only way to a commit. No option names just these, but they are what
        // remains of "all" without the refs.
        arguments << "--exclude=refs/*" << "--all";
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
