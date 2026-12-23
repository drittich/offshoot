#pragma once

#include <QMetaType>
#include <QString>

/// A state of the repository's files: a commit, or one of the two that aren't committed yet.
struct Revision {
    enum class Kind {
        /// No files at all, such as before the first commit.
        Empty,
        Commit,
        /// What is staged for the next commit.
        Index,
        /// The files on disk.
        WorkingDirectory,
    };

    Kind kind = Kind::Empty;
    /// The full id of a commit. Empty for the other kinds.
    QString commit = {};

    Revision() = default;
    Revision(Kind kind)
        : kind(kind)
    {
    }
    /// A commit, or for an empty id the state without any files.
    Revision(const QString &id)
        : kind(id.isEmpty() ? Kind::Empty : Kind::Commit)
        , commit(id)
    {
    }

    bool operator==(const Revision &) const = default;

    /// Whether this is the index or the working directory, which can change at any time.
    bool isUncommitted() const
    {
        return kind == Kind::Index || kind == Kind::WorkingDirectory;
    }
};
Q_DECLARE_METATYPE(Revision)
