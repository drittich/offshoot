#pragma once

#include "repository/status.h"
#include "repository/worktree.h"

#include <QByteArray>
#include <QList>

/// What is on disk in a worktree, to notice whether anything has changed since.
struct WorktreeContents {
    /// Differs if any file or folder has been added, removed, replaced or written to. Includes the state of an unfinished
    /// operation and the submodules' own repositories, which are inside the Git directory.
    QByteArray fingerprint;
    /// The folders that are repositories of their own, such as submodules and clones, relative to the worktree. A submodule that
    /// isn't checked out now has the name that Git stores it under.
    QList<QByteArray> repositories;

    bool operator==(const WorktreeContents &) const = default;
};

/// What removing a worktree deletes, besides the commits on no branch or tag that it has checked out.
struct WorktreeRemoval {
    Worktree worktree;
    /// Where the state of this worktree is, such as its HEAD.
    QByteArray gitDirectory = {};
    WorkingTreeStatus status = {};
    /// The files that Git was told not to check for changes, so that they aren't in the status even if they have some.
    QList<QByteArray> uncheckedFiles = {};
    /// Ignored files. A folder with nothing else in it stands for all of them, and ends with a slash.
    QList<QByteArray> ignored = {};
    WorktreeContents contents = {};
    /// A merge, rebase, cherry-pick, revert or bisect is unfinished there.
    bool isOperationUnfinished = false;
    /// That operation has set uncommitted changes aside, to restore them at its end.
    bool hasChangesSetAside = false;
    /// Git then removes it only if forced, even if nothing would be lost.
    bool hasSubmodules = false;

    bool operator==(const WorktreeRemoval &) const = default;

    /// Whether Git has to be told to delete it nevertheless. Never do that unless the user has seen all of this.
    bool needsForce() const
    {
        return !status.isClean() || hasSubmodules;
    }
};
