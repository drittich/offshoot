#include "repository/repository.h"

#include <memory>

namespace
{
/// NUL between the fields. A ref's name and tracking state can't contain the newline that ends each line.
constexpr char refFormat[] =
    "--format=%(refname)%00%(objecttype)%00%(objectname)%00%(*objecttype)%00%(*objectname)%00%(symref)%00%(HEAD)%00%(upstream)%00%(upstream:track,nobracket)"
    "%00%(if)%(worktreepath)%(then)*%(end)";
constexpr int refFieldCount = 10;

/// The fields of one stash, each followed by a NUL (-z supplies the last one).
constexpr char stashFormat[] = "--format=%H%x00%P%x00%gs";
constexpr int stashFieldCount = 3;

bool takePrefix(QByteArray &name, QByteArrayView prefix)
{
    if (!name.startsWith(prefix)) {
        return false;
    }
    name.remove(0, prefix.size());
    return true;
}

/// Reads "ahead 1, behind 2", "gone", or nothing when the two are equal.
Ref::Upstream parseUpstream(QByteArray name, const QByteArray &track)
{
    Ref::Upstream upstream;
    if (!takePrefix(name, "refs/remotes/")) {
        takePrefix(name, "refs/heads/");
    }
    upstream.name = QString::fromUtf8(name);
    upstream.isMissing = track == "gone";
    const QList<QByteArray> parts = track.split(',');
    for (const QByteArray &part : parts) {
        QByteArray count = part.trimmed();
        if (takePrefix(count, "ahead ")) {
            upstream.ahead = count.toInt();
        } else if (takePrefix(count, "behind ")) {
            upstream.behind = count.toInt();
        }
    }
    return upstream;
}

/// Adds the refs in for-each-ref's output. Returns whether there are any stashes.
bool parseRefs(const QByteArray &output, Refs &refs)
{
    bool hasStashes = false;
    const QList<QByteArray> lines = output.split('\n');
    for (const QByteArray &line : lines) {
        const QList<QByteArray> fields = line.split('\0');
        if (fields.size() != refFieldCount) {
            continue;
        }
        Ref ref{.fullName = fields[0], .object = fields[2]};
        QByteArray name = ref.fullName;
        if (name == "refs/stash") {
            hasStashes = true;
            continue;
        } else if (takePrefix(name, "refs/heads/")) {
            ref.kind = Ref::Kind::LocalBranch;
        } else if (takePrefix(name, "refs/remotes/")) {
            if (!fields[5].isEmpty()) {
                continue; // <remote>/HEAD only names the remote's default branch.
            }
            ref.kind = Ref::Kind::RemoteBranch;
        } else if (takePrefix(name, "refs/tags/")) {
            ref.kind = Ref::Kind::Tag;
        } else {
            continue;
        }
        ref.name = QString::fromUtf8(name);
        if (fields[1] == "commit") {
            ref.commit = QString::fromLatin1(fields[2]);
        } else if (fields[3] == "commit") {
            ref.commit = QString::fromLatin1(fields[4]);
        }
        ref.isAnnotated = fields[1] == "tag";
        ref.isCurrent = fields[6] == "*";
        ref.isCheckedOut = ref.isCurrent || !fields[9].isEmpty();
        if (!fields[7].isEmpty()) {
            ref.upstream = parseUpstream(fields[7], fields[8]);
        }
        refs.all.append(ref);
    }
    return hasStashes;
}

void parseStashes(const QByteArray &output, Refs &refs)
{
    const QList<QByteArray> fields = output.split('\0');
    for (int number = 0; (number + 1) * stashFieldCount <= fields.size(); ++number) {
        const qsizetype first = number * stashFieldCount;
        // The commit it was made on, the index, and the untracked files if it has any.
        const QStringList parents = QString::fromLatin1(fields[first + 1]).split(u' ');
        const QByteArray name = "stash@{" + QByteArray::number(number) + '}';
        refs.all.append(Ref{
            .kind = Ref::Kind::Stash,
            .fullName = name,
            .name = QString::fromLatin1(name),
            .commit = QString::fromLatin1(fields[first]),
            .message = QString::fromUtf8(fields[first + 2]),
            .base = parents.value(0),
            .untracked = parents.value(2),
        });
    }
}
}

QString Refs::remoteOf(const Ref &branch) const
{
    // A remote's name may itself contain slashes.
    QString longest;
    for (const QString &remote : remotes) {
        if (remote.size() > longest.size() && branch.name.startsWith(remote + QLatin1Char('/'))) {
            longest = remote;
        }
    }
    return longest.isEmpty() ? branch.name.section(QLatin1Char('/'), 0, 0) : longest;
}

QString Refs::nameOnRemote(const Ref &branch) const
{
    const QString remote = remoteOf(branch);
    return branch.name == remote ? branch.name : branch.name.sliced(remote.size() + 1);
}

Request Repository::loadRefs(Callback<Refs> done) const
{
    const auto request = GitRunner::newRequest();
    const GitArguments listRefs{"for-each-ref", "--sort=refname", refFormat, "refs/heads", "refs/remotes", "refs/tags", "refs/stash"};
    m_git.run(request, listRefs, [weak = std::weak_ptr(request), git = m_git, done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        Refs refs;
        const bool hasStashes = parseRefs(result.output, refs);

        git.run(weak.lock(), {"remote"}, [weak, git, done, refs, hasStashes](const GitResult &result) mutable {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            refs.remotes = QString::fromUtf8(result.output).split(u'\n', Qt::SkipEmptyParts);
            if (!hasStashes) {
                done(refs);
                return;
            }
            // "git stash list" is this command, but refuses to run in a bare repository.
            const GitArguments listStashes{"log", "-g", "-z", stashFormat, "--no-show-signature", "--no-color", "--encoding=UTF-8", "refs/stash", "--"};
            git.run(weak.lock(), listStashes, [done, refs](const GitResult &result) mutable {
                if (!result.ok()) {
                    done(std::unexpected(result.error));
                    return;
                }
                parseStashes(result.output, refs);
                done(refs);
            });
        });
    });
    return Request(request);
}
