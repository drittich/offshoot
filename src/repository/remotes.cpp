#include "repository/repository.h"

#include "git/credentials.h"
#include "git/transfer.h"
#include "repository/refname.h"

#include <KLocalizedString>

#include <algorithm>

namespace
{
/// Reads a boolean as Git does. A setting without a value, given as a null array, is on.
bool isTrue(const QByteArray &value)
{
    const QByteArray lower = value.toLower();
    return value.isNull() || lower == "true" || lower == "yes" || lower == "on" || value.toInt() != 0;
}

/// Reads "pull.rebase" and the same setting of a branch, which can also name a kind of rebase.
bool asksForRebase(const QByteArray &value)
{
    const QByteArray lower = value.toLower();
    return value.isNull() || !(lower.isEmpty() || lower == "false" || lower == "no" || lower == "off" || lower == "0");
}

/// Reads "pull.ff" and "merge.ff". Nothing for a value that Git doesn't know.
std::optional<FastForward> parseFastForward(const QByteArray &value)
{
    if (value == "only") {
        return FastForward::Only;
    }
    if (isTrue(value)) {
        return FastForward::WherePossible;
    }
    const QByteArray lower = value.toLower();
    const bool isFalse = lower.isEmpty() || lower == "false" || lower == "no" || lower == "off" || lower == "0";
    return isFalse ? std::optional(FastForward::Never) : std::nullopt;
}

/// Reads the output of "git config -z --get-regexp".
Remotes parseRemotes(const QByteArray &output)
{
    Remotes remotes;
    QMap<QString, Remote> byName;
    QHash<QString, bool> prunes;
    const QList<QByteArray> entries = output.split('\0');
    for (const QByteArray &entry : entries) {
        const qsizetype keyEnd = entry.indexOf('\n');
        const QByteArray key = keyEnd < 0 ? entry : entry.first(keyEnd);
        const QByteArray value = keyEnd < 0 ? QByteArray() : QByteArray(entry.constData() + keyEnd + 1, entry.size() - keyEnd - 1);
        if (key == "fetch.prune") {
            remotes.prunes = isTrue(value);
            continue;
        }
        if (key == "pull.rebase") {
            remotes.rebases = asksForRebase(value);
            continue;
        }
        if (key == "pull.ff" || key == "merge.ff") {
            (key == "pull.ff" ? remotes.pullFastForward : remotes.mergeFastForward) = parseFastForward(value);
            continue;
        }
        if (key == "push.default") {
            remotes.pushesToUpstream = value == "upstream" || value == "tracking"; // The old name of the same.
            continue;
        }
        // The name in the middle may itself contain dots.
        const qsizetype nameStart = key.indexOf('.') + 1;
        const qsizetype nameEnd = key.lastIndexOf('.');
        if (nameStart > nameEnd) {
            continue;
        }
        const QByteArray section = key.first(nameStart);
        const QByteArray setting = key.sliced(nameEnd + 1);
        const QString name = QString::fromUtf8(key.sliced(nameStart, nameEnd - nameStart));
        if (section == "branch.") {
            if (setting == "remote") {
                remotes.ofBranch.insert(name, QString::fromUtf8(value));
            } else if (setting == "merge") {
                remotes.followedRef.insert(name, QString::fromUtf8(value));
            } else {
                remotes.rebasesBranch.insert(name, asksForRebase(value));
            }
        } else if (setting == "url") {
            byName[name].urls << QString::fromUtf8(value);
        } else if (setting == "pushurl") {
            byName[name].pushUrls << QString::fromUtf8(value);
        } else if (setting == "prune") {
            prunes.insert(name, isTrue(value));
        }
    }
    for (auto [name, remote] : byName.asKeyValueRange()) {
        remote.name = name;
        remote.prunes = prunes.value(name, remotes.prunes);
        remotes.all << remote;
    }
    return remotes;
}

/// Changes the first address of a setting that may have several.
GitArguments replaceAddress(const QByteArray &key, const QStringList &addresses, const QString &address)
{
    // Unlike "git remote set-url", this can change one address of several.
    return {"config", "--local", "--fixed-value", "--replace-all", key, address.toUtf8(), addresses.first().toUtf8()};
}
}

const Remote *Remotes::find(const QString &name) const
{
    const auto found = std::ranges::find(all, name, &Remote::name);
    return found == all.end() ? nullptr : &*found;
}

const Remote *Remotes::defaultFor(const QString &branch) const
{
    if (const Remote *configured = find(ofBranch.value(branch))) {
        return configured;
    }
    return all.size() == 1 ? &all.first() : find(QStringLiteral("origin"));
}

std::optional<PullSource> Remotes::upstreamOf(const QString &branch) const
{
    const Remote *remote = find(ofBranch.value(branch));
    const QString ref = followedRef.value(branch);
    const QString prefix = QStringLiteral("refs/heads/");
    if (!remote || !ref.startsWith(prefix)) {
        return {};
    }
    return PullSource{.remote = remote->name, .branch = ref.sliced(prefix.size()), .isUpstream = true};
}

std::optional<PullSource> Remotes::localUpstreamOf(const QString &branch) const
{
    const QString ref = followedRef.value(branch);
    const QString prefix = QStringLiteral("refs/heads/");
    const PullSource upstream{.remote = ofBranch.value(branch), .branch = ref.sliced(qMin(prefix.size(), ref.size())), .isUpstream = true};
    return upstream.isLocal() && ref.startsWith(prefix) ? std::optional(upstream) : std::nullopt;
}

bool PullSource::isLocal() const
{
    return remote == QLatin1String(thisRepository);
}

QString PullSource::name() const
{
    return isLocal() ? branch : remote + QLatin1Char('/') + branch;
}

bool Remotes::rebasesOnPull(const QString &branch) const
{
    return rebasesBranch.value(branch, rebases);
}

QString shownAddress(const QString &address)
{
    return withoutCredentials(address);
}

QString editableAddress(const QString &address)
{
    return withoutPassword(address);
}

QString remoteNameProblem(const QString &name, const QList<Remote> &existing)
{
    // A remote's name becomes part of the names of its branches, so the same rules apply.
    if (const QString problem = refNameProblem(Ref::Kind::LocalBranch, name, {}); !problem.isEmpty()) {
        return problem;
    }
    for (const Remote &remote : existing) {
        if (remote.name == name) {
            return i18n("There is already a remote called “%1”.", name);
        }
        if (name.startsWith(remote.name + QLatin1Char('/')) || remote.name.startsWith(name + QLatin1Char('/'))) {
            return i18n("Git can’t have this remote as well as the existing remote “%1”.", remote.name);
        }
    }
    return {};
}

Request Repository::loadRemotes(Callback<Remotes> done) const
{
    const auto request = GitRunner::newRequest();
    const GitArguments arguments{"config", "-z", "--get-regexp", "^(remote\\..*\\.(url|pushurl|prune)|branch\\..*\\.(remote|merge|rebase)|fetch\\.prune|pull\\.rebase|(pull|merge)\\.ff|push\\.default)$"};
    m_git.run(request, arguments, [done](const GitResult &result) {
        // Exit code 1 means that nothing matches.
        if (result.ok() || result.exitCode == 1) {
            done(parseRemotes(result.output));
        } else {
            done(std::unexpected(result.error));
        }
    });
    return Request(request);
}

void Repository::fetch(const FetchOptions &options, const std::shared_ptr<Transfer> &transfer, Callback<void> done) const
{
    GitArguments arguments{"fetch", "--progress"};
    if (options.prune) {
        arguments << (*options.prune ? "--prune" : "--no-prune");
    }
    if (options.remote.isEmpty()) {
        arguments << "--all";
    } else {
        arguments << "--" << options.remote.toUtf8();
    }
    m_git.runTransfer(transfer, arguments, [done](const GitResult &result) {
        if (result.ok()) {
            done({});
        } else {
            done(std::unexpected(result.error));
        }
    });
}

void Repository::addRemote(const RemoteSettings &settings, Callback<void> done) const
{
    QList<GitArguments> commands{{"remote", "add", "--", settings.name.toUtf8(), settings.url.toUtf8()}};
    if (!settings.pushUrl.isEmpty()) {
        commands << GitArguments{"remote", "set-url", "--push", "--", settings.name.toUtf8(), settings.pushUrl.toUtf8()};
    }
    changeInSteps(commands, done);
}

void Repository::changeRemote(const Remote &remote, const RemoteSettings &settings, Callback<void> done) const
{
    const QByteArray name = remote.name.toUtf8();
    QList<GitArguments> commands;
    // An address whose password was left out for editing hasn't changed.
    if (settings.url != editableAddress(remote.urls.value(0))) {
        commands << (remote.urls.size() > 1 ? replaceAddress("remote." + name + ".url", remote.urls, settings.url)
                                            : GitArguments{"remote", "set-url", "--", name, settings.url.toUtf8()});
    }
    if (settings.pushUrl != editableAddress(remote.pushUrls.value(0))) {
        const QByteArray key = "remote." + name + ".pushurl";
        if (settings.pushUrl.isEmpty()) {
            commands << GitArguments{"config", "--local", "--fixed-value", "--unset-all", key, remote.pushUrls.first().toUtf8()};
        } else {
            commands << (remote.pushUrls.size() > 1 ? replaceAddress(key, remote.pushUrls, settings.pushUrl)
                                                    : GitArguments{"remote", "set-url", "--push", "--", name, settings.pushUrl.toUtf8()});
        }
    }
    if (settings.name != remote.name) {
        commands << GitArguments{"remote", "rename", "--no-progress", "--", name, settings.name.toUtf8()};
    }
    changeInSteps(commands, done);
}

void Repository::removeRemote(const Remote &remote, Callback<void> done) const
{
    change({"remote", "remove", "--", remote.name.toUtf8()}, done);
}
