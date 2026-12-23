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

/// A remote's branch to pull from.
struct PullSource {
    QString remote;
    /// The name on the remote, without "refs/heads/".
    QString branch;
    /// It is the current branch's upstream. Pulling then fetches everything from the remote, as "git pull" does, and otherwise only this branch.
    bool isUpstream = false;
};

struct Remotes {
    /// Sorted by name.
    QList<Remote> all;
    /// The remote each local branch is configured to use, by the branch's name without "refs/heads/".
    QHash<QString, QString> ofBranch;
    /// The ref on that remote that each local branch is configured to follow, such as "refs/heads/main".
    QHash<QString, QString> followedRef;
    /// The local branches that have a setting of their own for whether "git pull" rebases.
    QHash<QString, bool> rebasesBranch;
    /// Whether "git pull" rebases the other branches.
    bool rebases = false;
    /// Whether "git push" sends a branch to its upstream even if that has another name.
    bool pushesToUpstream = false;
    /// Whether a fetch from all remotes prunes unless told otherwise.
    bool prunes = false;

    /// The remote with this name, or null.
    const Remote *find(const QString &name) const;
    /// The remote to use for @p branch if the user doesn't choose: the configured one, else the only one, else "origin". Null if none of these exist.
    const Remote *defaultFor(const QString &branch) const;
    /// The branch that a local branch follows. Nothing if it has no upstream, or none on a configured remote.
    std::optional<PullSource> upstreamOf(const QString &branch) const;
    /// Whether the user's Git configuration asks for a rebase instead of a merge when pulling into @p branch.
    bool rebasesOnPull(const QString &branch) const;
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
