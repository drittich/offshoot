#pragma once

/// How to bring another branch's commits into the current one.
enum class MergeMode {
    /// Just move the branch if it has no commits of its own, or else create a merge commit.
    FastForward,
    /// Always create a merge commit.
    MergeCommit,
    /// Stage all the changes, without committing them or recording a merge.
    Squash,
};

/// How a merge that didn't fail ended.
enum class MergeOutcome {
    /// The current branch already contained everything.
    AlreadyUpToDate,
    FastForwarded,
    Merged,
    /// The changes are staged.
    Squashed,
    /// The other branch has commits of its own, but they make no difference to the files.
    NothingToSquash,
    /// Git stopped for the user to resolve conflicts. See Repository::loadOperation().
    Conflicts,
};
