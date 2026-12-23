#pragma once

#include "repository/diff.h"
#include "repository/tree.h"

#include <QByteArray>

#include <optional>

/// A version of a file that the repository stores, as a commit or the index has it.
struct StoredFile {
    QByteArray path;
    /// The blob id.
    QByteArray id;
};

/// The version that a change led to or, for a deleted file, the one it had. Empty if that is only on disk, or if it is a link
/// or submodule.
std::optional<StoredFile> storedFile(const ChangedFile &file);
/// The version in a tree. Empty for a link or submodule.
std::optional<StoredFile> storedFile(const TreeFile &file);
