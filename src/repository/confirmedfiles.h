#pragma once

#include "git/gitrunner.h"
#include "repository/diff.h"

#include <QList>

#include <optional>

/// Explains which of the files that are about to lose changes weren't in the confirmation, because they have
/// changed since. Empty if all were.
std::optional<GitError> unconfirmedFilesError(const QList<ChangedFile> &files, const QList<ChangedFile> &confirmed);
