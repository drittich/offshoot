#pragma once

/// What to do with a single commit on the current branch.
enum class ApplyMode {
    /// Make the same changes in a new commit.
    CherryPick,
    /// Undo its changes in a new commit.
    Revert,
};

/// How a step of a cherry-pick or revert that didn't fail ended.
struct ApplyResult {
    /// Git stopped for the user to resolve conflicts. See Repository::loadOperation().
    bool hasConflicts = false;
    /// How many commits were left out because they would have changed nothing.
    int emptyCommits = 0;
};
