#pragma once

#include "repository/commit.h"
#include "repository/remote.h"

#include <QByteArray>
#include <QString>

/// What Repository::fetchForPull() got, ready to be merged or rebased onto.
struct FetchedBranch {
    /// Where the current branch is after the fetch.
    QString currentCommit;
    /// The commit that was fetched. Only its ids and subject are filled in.
    Commit commit = {};
    /// The full name of the remote branch if it points at the commit, or else the commit's id.
    QByteArray revision = {};
    /// The current branch has no commits of its own, so it only has to move forward.
    bool canFastForward = false;
    /// The current branch already contains the commit.
    bool isContained = false;
    /// The current branch has commits that were once on the remote branch and have been removed from it since.
    bool wasRewritten = false;
};
