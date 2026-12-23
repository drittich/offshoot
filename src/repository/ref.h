#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

/// The name of a branch, remote branch or tag without "refs/heads/" or the like. Any other name stays as it is.
QByteArray shortRefName(const QByteArray &fullName);

/// A branch, remote branch, tag or stash.
struct Ref {
    enum class Kind {
        LocalBranch,
        RemoteBranch,
        Tag,
        Stash,
    };

    /// The remote-tracking branch a local branch is compared with.
    struct Upstream {
        /// Without "refs/remotes/", such as "origin/main". Empty when the branch has no upstream.
        QString name;
        /// The upstream is configured but doesn't exist, usually because it was deleted on the remote.
        bool isMissing = false;
        int ahead = 0;
        int behind = 0;
    };

    Kind kind = Kind::LocalBranch;
    /// The exact bytes to give Git, such as "refs/heads/main". A stash has "stash@{0}".
    QByteArray fullName = {};
    /// The name without its "refs/…/" prefix. Remote branches keep the remote's name in front.
    QString name = {};
    /// The object it points at: a commit, or for an annotated tag the tag object.
    QByteArray object = {};
    /// The commit it points at, through any annotated tags. Empty for a tag of something else.
    QString commit = {};
    /// The branch checked out in this working tree.
    bool isCurrent = false;
    /// A branch checked out in this or another working tree, which Git therefore refuses to delete.
    bool isCheckedOut = false;
    /// A tag with a message of its own.
    bool isAnnotated = false;
    Upstream upstream = {};
    /// For a stash, its message.
    QString message = {};
    /// For a stash, the commit it was made on.
    QString base = {};
    /// For a stash, the commit that holds its untracked files and nothing else, or empty if it has none.
    QString untracked = {};
};

struct Refs {
    /// Local branches, remote branches and tags, each sorted by name, then stashes, newest first.
    QList<Ref> all;
    /// The configured remotes, including any that have no branches here.
    QStringList remotes;

    /// The remote that a remote branch belongs to.
    QString remoteOf(const Ref &branch) const;
    /// The name a remote branch has on its remote, such as "main" for "origin/main".
    QString nameOnRemote(const Ref &branch) const;
};
