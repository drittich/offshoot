#pragma once

#include "repository/conflict.h"

#include <QByteArray>
#include <QList>
#include <QString>

/// Something that Git started and couldn't finish, usually because of conflicts.
struct Operation {
    enum class Kind {
        None,
        Merge,
        Rebase,
        CherryPick,
        Revert,
        /// "git am".
        ApplyPatches,
        /// Files are in conflict, but there is nothing to continue or abort, as after popping a stash or a squash merge.
        Conflicts,
    };

    Kind kind = Kind::None;
    /// The full id of the commit being merged, rebased, cherry-picked or reverted. Empty if there isn't one, or it isn't known.
    QString commit = {};
    /// Its abbreviated id and its subject.
    QString shortCommit = {};
    QString subject = {};
    /// For a merge, the branch or tag that points at the commit, such as "topic" or "origin/topic". Empty if there is none.
    QString commitName = {};
    /// For a rebase, the commit that the branch is being rebased onto, and a branch or tag that points at it, if there is one.
    QString onto = {};
    QString ontoName = {};
    /// For a rebase, the branch being rebased. Empty if HEAD was detached.
    QString rebasedBranch = {};
    /// For a rebase, which step it stopped at, counted from 1, and how many there are. 0 if that isn't known.
    int step = 0;
    int stepCount = 0;
    /// Whether the app can leave out the commit it stopped at. See Repository::skipRebasedCommit() and skipCommit().
    bool canBeSkipped = false;
    /// The message of the stash that the conflicts come from, if they do.
    QString stash = {};
    /// What aborting does. A series of cherry-picks or reverts may have created commits already.
    enum class AbortEffect {
        RestoresState,
        /// Also removes the commits that the series has created.
        RemovesCommits,
        /// The user has committed since, so Git only forgets the rest of the series.
        KeepsEverything,
    };
    AbortEffect abortEffect = AbortEffect::RestoresState;
    /// The files that are still in conflict.
    QList<Conflict> conflicts = {};

    bool operator==(const Operation &) const = default;

    /// Whether the app can continue and abort this kind. See Repository::continueOperation().
    bool canBeFinished() const
    {
        return kind == Kind::Merge || kind == Kind::Rebase || isApplying();
    }

    /// Whether this is a cherry-pick or a revert.
    bool isApplying() const
    {
        return kind == Kind::CherryPick || kind == Kind::Revert;
    }
};
