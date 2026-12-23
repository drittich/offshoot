#pragma once

#include <QByteArray>

/// A file as a commit has it, or a link or submodule in its place. The path is the bytes Git gave.
struct TreeFile {
    enum class Kind {
        File,
        /// Its contents are the path it leads to.
        SymbolicLink,
        /// Another repository. The commit doesn't have its contents, only which commit of it belongs here.
        Submodule,
    };

    Kind kind = Kind::File;
    QByteArray path;
    /// The blob id, or the commit for a submodule.
    QByteArray id;

    bool operator==(const TreeFile &) const = default;
};
