#pragma once

#include <QByteArray>
#include <QDate>
#include <QString>

/// Which part of the history to show. By default, all of it.
struct HistoryFilter {
    enum class Branches {
        All,
        Current,
        /// Those that match branchPattern.
        Matching,
    };

    /// Text to find in the whole message, ignoring case.
    QString message = {};
    /// Text to find in the author's name or email address, ignoring case.
    QString author = {};
    /// The start of the commit's full id.
    QString id = {};
    /// A file or folder, relative to the repository's root. These are the bytes Git uses, and wildcards have no meaning.
    QByteArray path = {};
    /// The first and last author date, in local time. Either can be null.
    QDate since = {};
    QDate until = {};

    Branches branches = Branches::All;
    /// Parts of branch names, separated by spaces. One with *, ? or [ in it must match the whole name.
    QString branchPattern = {};
    /// Whether to show remote branches and tags, and the commits that only they lead to.
    bool showsRemoteBranches = true;
    bool showsTags = true;

    bool operator==(const HistoryFilter &) const = default;

    /// Whether anything may be left out.
    bool isActive() const
    {
        return *this != HistoryFilter();
    }
    /// Whether commits can be left out between others, so that a commit's parents may be missing.
    bool omitsParents() const
    {
        return !message.isEmpty() || !author.isEmpty() || !id.isEmpty() || !path.isEmpty() || since.isValid() || until.isValid();
    }
};
