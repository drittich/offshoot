#pragma once

#include "git/gitrunner.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <optional>

/// What to push where.
struct PushOptions {
    /// Lets a push take commits off the remote branch.
    struct Overwrite {
        /// Where the remote branch was when the user agreed. If it is anywhere else by now, nothing happens.
        QByteArray remoteCommit;
        /// Where the local branch was. The same applies.
        QByteArray localCommit;
    };

    /// The local branch's full name.
    QByteArray source;
    QString remote;
    /// The branch's name on the remote, without "refs/heads/".
    QString branch;
    /// The full names of tags to push too. The remote then takes either everything or nothing.
    QList<QByteArray> tags = {};
    /// Whether the local branch should follow the remote one from now on.
    bool setUpstream = false;
    std::optional<Overwrite> overwrite = {};
};

/// Why a remote branch or tag wasn't changed.
struct PushRejection {
    enum class Reason {
        /// The remote branch has commits that were never fetched.
        UnknownCommits,
        /// The remote branch has commits that were fetched but aren't on the local branch.
        MissingCommits,
        /// The remote branch isn't where the user was told.
        Moved,
        /// The remote has another tag of that name.
        TagExists,
        /// The server doesn't allow it.
        Refused,
        Other,
    };

    Reason reason;
    /// The full name on the remote.
    QByteArray ref;
    /// Git's or the server's reason, in a few words.
    QString message;
};

/// How a push ended that reached the remote.
struct PushReport {
    /// Set if anything was rejected.
    std::optional<PushRejection> rejection = {};
    /// The command and its output, to show with a rejection.
    GitError error = {};
    /// The remote branch already had everything.
    bool wasUpToDate = false;
    /// The branch to delete didn't exist on the remote any more.
    bool wasGone = false;
    /// How many tags the remote didn't have yet.
    int newTags = 0;
};
