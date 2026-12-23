#pragma once

#include "repository/diff.h"

#include <QList>

struct WorkingTreeStatus;

/// What a reset does to the index and the files, besides moving the branch.
enum class ResetMode {
    /// Changes neither.
    Soft,
    /// Makes the index the same as the commit.
    Mixed,
    /// Makes the index and the tracked files the same as the commit.
    Hard,
};

/// The files whose uncommitted changes a hard reset discards. It leaves the contents of submodules alone.
QList<ChangedFile> discardedByReset(const WorkingTreeStatus &status);
