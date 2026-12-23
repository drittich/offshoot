#pragma once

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
    /// The full id of the commit being merged, cherry-picked or reverted. Empty if there isn't one, or it isn't known.
    QString commit = {};
    /// For a merge, the branch or tag that points at the commit, such as "topic" or "origin/topic". Empty if there is none.
    QString commitName = {};
    /// The files that are still in conflict, as the bytes git printed.
    QList<QByteArray> conflicts = {};

    bool operator==(const Operation &) const = default;

    /// Whether the app can continue and abort this kind. See Repository::continueOperation().
    bool canBeFinished() const
    {
        return kind == Kind::Merge;
    }
};
