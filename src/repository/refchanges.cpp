#include "repository/repository.h"

#include <KLocalizedString>

namespace
{
/// The name as "git branch" wants it: the exact bytes after "refs/heads/".
QByteArray branchName(const Ref &branch)
{
    return branch.fullName.sliced(qstrlen("refs/heads/"));
}

/// Reads the ids and subjects of the commits that "git log" selects.
Request loadSubjects(const GitRunner &git, const GitArguments &revisions, const Repository::Callback<QList<Commit>> &done)
{
    const GitArguments arguments =
        GitArguments{"log", "-z", "--format=%H%x00%h%x00%s", "--no-show-signature", "--no-color", "--encoding=UTF-8"} + revisions + GitArguments{"--"};
    const auto request = GitRunner::newRequest();
    git.run(request, arguments, [done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        QList<Commit> commits;
        const QList<QByteArray> fields = result.output.split('\0');
        for (qsizetype first = 0; first + 2 < fields.size(); first += 3) {
            commits.append(Commit{
                .id = QString::fromLatin1(fields[first]),
                .shortId = QString::fromLatin1(fields[first + 1]),
                .subject = QString::fromUtf8(fields[first + 2]),
                .author = {},
                .authorDate = {},
                .parents = {},
            });
        }
        done(commits);
    });
    return Request(request);
}
}

Request Repository::loadCommitsOnlyOn(const Ref &ref, const Head &head, Callback<QList<Commit>> done) const
{
    GitArguments revisions{ref.fullName, "--not"};
    for (const char *kind : {"refs/heads", "refs/remotes", "refs/tags"}) {
        // An exclusion only applies to the next pattern.
        revisions << "--exclude=" + ref.fullName << QByteArray("--glob=") + kind;
    }
    if (!head.commit.isEmpty()) {
        revisions << head.commit.toLatin1();
    }
    return loadSubjects(m_git, revisions, done);
}

Request Repository::loadCommitsBetween(const QString &from, const QString &to, Callback<QList<Commit>> done) const
{
    return loadSubjects(m_git, {from.toLatin1(), "--not", to.toLatin1()}, done);
}

Request Repository::loadCommitsOnNoRef(const QStringList &commits, Callback<QList<Commit>> done) const
{
    GitArguments revisions;
    for (const QString &commit : commits) {
        revisions << commit.toLatin1();
    }
    return loadSubjects(m_git, revisions << "--not" << "--branches" << "--remotes" << "--tags", done);
}

Request Repository::loadParents(const Commit &commit, Callback<QList<Commit>> done) const
{
    GitArguments parents{"--no-walk=unsorted"};
    for (const QString &parent : commit.parents) {
        parents << parent.toLatin1();
    }
    return loadSubjects(m_git, parents, done);
}

void Repository::createBranch(const QString &name, const QString &commit, Callback<void> done) const
{
    change({"branch", "--no-track", "--", name.toUtf8(), commit.toLatin1()}, done);
}

void Repository::renameBranch(const Ref &branch, const QString &name, Callback<void> done) const
{
    change({"branch", "--move", "--", branchName(branch), name.toUtf8()}, done);
}

void Repository::createTag(const QString &name, const QString &commit, const QString &message, Callback<void> done) const
{
    if (message.isEmpty()) {
        // With tag.gpgSign set, it would otherwise become a signed tag, which isn't lightweight.
        change({"tag", "--no-sign", "--", name.toUtf8(), commit.toLatin1()}, done);
    } else {
        // The default clean-up drops lines that start with #.
        change({"tag", "--annotate", "--cleanup=whitespace", "--message=" + message.toUtf8(), "--", name.toUtf8(), commit.toLatin1()}, done);
    }
}

void Repository::deleteRef(const Ref &ref, Callback<void> done) const
{
    if (ref.kind == Ref::Kind::Tag) {
        // Unlike "git tag --delete", this checks what the tag points at.
        change({"update-ref", "--no-deref", "-d", ref.fullName, ref.object}, done);
        return;
    }
    Q_ASSERT(ref.kind == Ref::Kind::LocalBranch);
    // "git branch" also removes the branch's configuration, but can't check where it points.
    const GitArguments readBranch{"rev-parse", "--verify", ref.fullName};
    m_git.runChange(readBranch, [ref, done, repository = *this](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
        } else if (result.output.trimmed() != ref.object) {
            GitError error = result.error;
            error.output = i18n("The branch has changed since the confirmation was shown: it was at %1 and is now at %2.",
                                QString::fromLatin1(ref.object),
                                QString::fromLatin1(result.output.trimmed()));
            done(std::unexpected(error));
        } else {
            repository.change({"branch", "--delete", "--force", "--", branchName(ref)}, done);
        }
    });
}
