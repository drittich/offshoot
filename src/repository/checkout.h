#pragma once

#include <QByteArray>
#include <QString>

/// What to check out: a local branch, a new branch, or a commit on its own.
struct CheckoutTarget {
    /// The commit that the files will come from.
    QString commit;
    /// The full name of the local branch to switch to. Empty if there is none yet, or for no branch at all.
    QByteArray branch = {};
    /// The name of a branch to create at the commit. With neither, HEAD becomes detached.
    QString newBranch = {};
    /// The full name of the remote branch that the new branch is to track, or empty.
    QByteArray upstream = {};
};
