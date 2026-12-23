#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

/// One of the working trees of a repository, or a bare repository itself, which Git lists with them.
struct Worktree {
    /// The absolute path of its folder. These are bytes because it need not be valid UTF-8.
    QByteArray path;
    /// The full name of the branch checked out there, such as "refs/heads/main". Empty if HEAD is detached.
    QByteArray branch = {};
    /// The commit checked out there. Empty if the branch has no commits yet, or if there is no working tree.
    QString commit = {};
    /// Abbreviated commit, set only when HEAD is detached.
    QString shortCommit = {};
    /// The one that the repository was created with. Git can't remove or lock it.
    bool isMain = false;
    /// The one that this Repository is.
    bool isOpen = false;
    /// The repository is bare, so there are no files. Only the main one can be that.
    bool isBare = false;
    bool isLocked = false;
    /// Why it is locked, if whoever locked it gave a reason.
    QString lockReason = {};
    /// Git would remove the entry when cleaning up. It never does that while the worktree is locked.
    bool isPrunable = false;
    /// Its folder doesn't exist. A prunable one can also have a folder that has lost its connection to the repository.
    bool isMissing = false;

    /// The name of its folder.
    QByteArray name() const;

    /// The entry can be cleaned up, because its folder is gone and nobody has locked it.
    bool canBeCleanedUp() const
    {
        return isMissing && !isLocked && !isMain && !isOpen;
    }

    bool operator==(const Worktree &) const = default;
};

/// The others whose folders are inside this one's, and would be deleted with it.
QList<Worktree> worktreesInside(const Worktree &worktree, const QList<Worktree> &all);
/// The commits of those whose HEAD is detached, which no branch need have.
QStringList detachedCommits(const QList<Worktree> &worktrees);
