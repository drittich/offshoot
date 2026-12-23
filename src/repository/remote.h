#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

struct Remote {
    QString name;
    /// Where to fetch from, exactly as configured. Use shownAddress() for display. Usually just one.
    QStringList urls = {};
    /// Where to push to, if that differs. Usually none.
    QStringList pushUrls = {};
    /// Whether a fetch prunes unless told otherwise.
    bool prunes = false;
};

struct Remotes {
    /// Sorted by name.
    QList<Remote> all;
    /// The remote each local branch is configured to use, by the branch's name without "refs/heads/".
    QHash<QString, QString> ofBranch;
    /// Whether a fetch from all remotes prunes unless told otherwise.
    bool prunes = false;

    /// The remote with this name, or null.
    const Remote *find(const QString &name) const;
    /// The remote to use for @p branch if the user doesn't choose: the configured one, else the only one, else "origin". Null if none of these exist.
    const Remote *defaultFor(const QString &branch) const;
};

/// What a user can choose about a remote.
struct RemoteSettings {
    QString name;
    QString url;
    /// Empty to push to the same address.
    QString pushUrl;
};

struct FetchOptions {
    /// The remote's name, or empty for all.
    QString remote;
    /// Whether to delete remote branches that no longer exist on the remote. The configuration decides if this isn't set.
    std::optional<bool> prune = {};
};

/// An address for display, without any credentials.
QString shownAddress(const QString &address);
/// An address for editing. Only its password is left out.
QString editableAddress(const QString &address);

/// Explains why a remote can't have this name, or returns an empty string if it can. When renaming, leave the remote out of @p existing.
QString remoteNameProblem(const QString &name, const QList<Remote> &existing);
