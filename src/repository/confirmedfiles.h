#pragma once

#include "git/gitrunner.h"
#include "repository/diff.h"
#include "repository/filestamp.h"

#include <QList>

#include <optional>

/// Uncommitted work that the user was told will be lost.
struct ConfirmedFiles {
    QList<ChangedFile> files;
    /// Taken before the user was asked.
    FileStamps stamps;
};

/// Explains which of the files that are about to lose changes aren't as they were when the user agreed to that, in the
/// index or on disk. Empty if all are. @p stamps are those of @p files now.
std::optional<GitError> unconfirmedFilesError(const QList<ChangedFile> &files, const FileStamps &stamps, const ConfirmedFiles &confirmed);
