#pragma once

#include <QByteArray>
#include <QHash>

#include <sys/types.h>

/// Tells whether a file on disk has been changed or replaced, without reading it. All zero if there is no file.
struct FileStamp {
    dev_t device = 0;
    ino_t inode = 0;
    mode_t mode = 0;
    off_t size = 0;
    /// When the contents and when anything about the file last changed, in nanoseconds.
    qint64 modified = 0;
    qint64 changed = 0;

    bool operator==(const FileStamp &) const = default;
};

/// The stamps of files, by path.
using FileStamps = QHash<QByteArray, FileStamp>;
