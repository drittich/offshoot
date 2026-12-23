#include "app/recentrepositories.h"

#include "app/settingssync.h"

#include <KConfigGroup>
#include <KSharedConfig>

namespace
{
constexpr char pathsKey[] = "Paths";
constexpr char lastOpenKey[] = "LastOpen";

/// The stored settings, including what another running instance has written since.
KConfigGroup settings()
{
    const KSharedConfig::Ptr config = KSharedConfig::openConfig();
    config->reparseConfiguration();
    return config->group(QStringLiteral("Recent Repositories"));
}
}

QStringList RecentRepositories::list()
{
    return settings().readEntry(pathsKey, QStringList());
}

void RecentRepositories::add(const QString &root)
{
    KConfigGroup group = settings();
    QStringList paths = group.readEntry(pathsKey, QStringList());
    paths.removeAll(root);
    paths.prepend(root);
    group.writeEntry(pathsKey, paths);
    group.writeEntry(lastOpenKey, root);
    syncSettings(group);
}

void RecentRepositories::remove(const QString &root)
{
    KConfigGroup group = settings();
    QStringList paths = group.readEntry(pathsKey, QStringList());
    paths.removeAll(root);
    group.writeEntry(pathsKey, paths);
    if (group.readEntry(lastOpenKey, QString()) == root) {
        group.deleteEntry(lastOpenKey);
    }
    syncSettings(group);
}

QString RecentRepositories::lastOpen()
{
    return settings().readEntry(lastOpenKey, QString());
}

void RecentRepositories::clearLastOpen()
{
    KConfigGroup group = settings();
    group.deleteEntry(lastOpenKey);
    syncSettings(group);
}
