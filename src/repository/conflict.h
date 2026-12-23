#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

/// One of the two versions that Git couldn't combine.
///
/// These are Git's own terms, and easy to take the wrong way round: during a rebase, "ours" is the branch being
/// rebased onto and "theirs" the user's own commit. Never show them. See conflictSides() for names that are clear.
enum class ConflictSide {
    /// What was checked out when Git applied the change.
    Ours,
    /// The change that Git was applying.
    Theirs,
};

/// A file in conflict, as the versions of it that the index holds.
struct Conflict {
    struct Version {
        /// Git's file mode, such as 0100644, or 0 if this version has no such file.
        int mode = 0;
        /// The blob's id, or the commit's for a submodule.
        QByteArray id = {};

        bool operator==(const Version &) const = default;

        bool exists() const
        {
            return mode != 0;
        }
    };

    /// The bytes git printed.
    QByteArray path;
    /// What both sides started from.
    Version base = {};
    Version ours = {};
    Version theirs = {};

    bool operator==(const Conflict &) const = default;

    const Version &version(ConflictSide side) const
    {
        return side == ConflictSide::Ours ? ours : theirs;
    }
    bool isSubmodule() const;
    /// Whether taking this side gives its own version of the file, or deletes it. If only one side has the file and there is
    /// no base, both sides renamed something, and Git has put its attempt to combine them there, perhaps with conflict markers.
    bool canUse(ConflictSide side) const;
    /// Whether a merge tool can work on it: both sides have the file, and it is an ordinary one.
    bool canUseMergeTool() const;
};

/// Reads the output of "git ls-files -z --unmerged".
QList<Conflict> parseConflicts(const QByteArray &output);

/// How running the merge tool on a file ended.
struct MergeToolResult {
    bool isResolved = false;
    /// What Git and the tool printed.
    QString output = {};
};
