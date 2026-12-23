#pragma once

#include "git/gitrunner.h"
#include "repository/diff.h"

#include <QList>

/// The work that isn't committed yet.
struct WorkingTreeStatus {
    /// What differs between HEAD and the index. Files in conflict are only in unstaged.
    QList<ChangedFile> staged;
    /// What differs between the index and the files on disk, including conflicted and untracked files, but not ignored ones.
    /// A conflicted file's old mode and id are those of the current branch's version.
    QList<ChangedFile> unstaged;

    bool operator==(const WorkingTreeStatus &) const = default;

    /// The changed files that Git already knows, each once: everything except the untracked ones.
    QList<ChangedFile> tracked() const;

    bool isClean() const
    {
        return staged.isEmpty() && unstaged.isEmpty();
    }
};

/// The command that lists the uncommitted changes, whatever the user's configuration, and how to read its output.
GitArguments statusCommand();
WorkingTreeStatus parseStatus(const QByteArray &output);
