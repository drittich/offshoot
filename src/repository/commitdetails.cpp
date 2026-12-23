#include "repository/commitdetails.h"
#include "repository/repository.h"

Request Repository::loadCommitDetails(const QString &id, Callback<CommitDetails> done) const
{
    const auto request = GitRunner::newRequest();
    const GitArguments arguments{"log",
                                 "-z",
                                 "--no-walk",
                                 "--format=%aN%x00%aE%x00%at%x00%cN%x00%cE%x00%ct%x00%B",
                                 "--no-show-signature",
                                 "--no-notes",
                                 "--no-color",
                                 "--encoding=UTF-8",
                                 id.toLatin1(),
                                 "--"};
    m_git.run(request, arguments, [done](const GitResult &result) {
        const QList<QByteArray> fields = result.output.split('\0');
        if (!result.ok() || fields.size() < 7) {
            done(std::unexpected(result.error));
            return;
        }
        CommitDetails details{
            .author = {QString::fromUtf8(fields[0]), QString::fromUtf8(fields[1])},
            .authorDate = QDateTime::fromSecsSinceEpoch(fields[2].toLongLong()),
            .committer = {QString::fromUtf8(fields[3]), QString::fromUtf8(fields[4])},
            .commitDate = QDateTime::fromSecsSinceEpoch(fields[5].toLongLong()),
            .message = QString::fromUtf8(fields[6]),
        };
        while (details.message.endsWith(u'\n')) {
            details.message.chop(1);
        }
        done(details);
    });
    return Request(request);
}

Request Repository::loadContainingRefs(const QString &id, Callback<ContainingRefs> done) const
{
    const auto request = GitRunner::newRequest();
    // Neither field can contain a newline. Symbolic refs such as origin/HEAD only repeat another ref.
    const GitArguments arguments{
        "for-each-ref", "--format=%(refname)%00%(symref)", "--contains=" + id.toLatin1(), "refs/heads/", "refs/remotes/", "refs/tags/"};
    m_git.run(request, arguments, [done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        ContainingRefs refs;
        const QList<QByteArray> lines = result.output.split('\n');
        for (const QByteArray &line : lines) {
            const qsizetype separator = line.indexOf('\0');
            if (separator < 0 || separator + 1 < line.size()) {
                continue;
            }
            const QByteArray name = line.first(separator);
            if (name.startsWith("refs/tags/")) {
                refs.tags << QString::fromUtf8(name.sliced(qstrlen("refs/tags/")));
            } else if (name.startsWith("refs/heads/")) {
                refs.branches << QString::fromUtf8(name.sliced(qstrlen("refs/heads/")));
            } else {
                refs.branches << QString::fromUtf8(name.sliced(qstrlen("refs/remotes/")));
            }
        }
        done(refs);
    });
    return Request(request);
}

Request Repository::loadNearestTag(const QString &id, Callback<NearestTag> done) const
{
    const auto request = GitRunner::newRequest();
    // With --always, a commit without a tag gives its bare id instead of an error.
    const GitArguments arguments{"describe", "--tags", "--long", "--always", "--abbrev=40", id.toLatin1()};
    m_git.run(request, arguments, [done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        // <tag>-<distance>-g<id>, where the tag itself may contain hyphens.
        const QByteArray output = result.output.trimmed();
        const qsizetype idStart = output.lastIndexOf("-g");
        const qsizetype distanceStart = idStart > 0 ? output.lastIndexOf('-', idStart - 1) : -1;
        NearestTag tag;
        if (distanceStart > 0) {
            tag.name = QString::fromUtf8(output.first(distanceStart));
            tag.distance = output.sliced(distanceStart + 1, idStart - distanceStart - 1).toInt();
        }
        done(tag);
    });
    return Request(request);
}
