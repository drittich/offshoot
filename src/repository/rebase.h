#pragma once

#include "repository/commit.h"
#include "repository/diff.h"

#include <QList>

/// What a rebase of the current branch would do.
struct RebasePlan {
    /// The commits that get a new place, oldest first.
    QList<Commit> moved = {};
    /// The branch's commits that are left out, because the target already has the same changes.
    QList<Commit> alreadyThere = {};
    /// How many merge commits are left out. The commits they merged are moved one after another.
    qsizetype mergeCount = 0;
    /// The branch is already on top of the target.
    bool isUpToDate = false;
    /// The uncommitted changes that keep Git from starting.
    QList<ChangedFile> uncommitted = {};
};

/// Where a rebase that didn't fail has got to.
struct RebaseOutcome {
    /// Whether it is complete. Otherwise Git stopped for the user, usually to resolve conflicts. See Repository::loadOperation().
    bool isFinished = false;
    /// The commits that didn't make it into the finished branch, because they were skipped or nothing was left of their changes, oldest first.
    /// Those that the target already had at the start aren't included.
    QList<Commit> leftOut = {};
};
