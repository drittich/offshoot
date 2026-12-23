#include "views/changecounts.h"

#include <KLocalizedString>

#include <QStringList>

#include <algorithm>

QString changeCounts(const QList<ChangedFile> &files)
{
    using Status = ChangedFile::Status;
    QStringList parts;
    const auto add = [&](Status status, const KLocalizedString &text) {
        if (const auto count = std::ranges::count(files, status, &ChangedFile::status)) {
            parts << text.subs(count).toString();
        }
    };
    add(Status::Conflicted, ki18ncp("@info number of files", "%1 conflicted", "%1 conflicted"));
    add(Status::Modified, ki18ncp("@info number of files", "%1 modified", "%1 modified"));
    add(Status::Added, ki18ncp("@info number of files", "%1 added", "%1 added"));
    add(Status::Deleted, ki18ncp("@info number of files", "%1 deleted", "%1 deleted"));
    add(Status::Renamed, ki18ncp("@info number of files", "%1 renamed", "%1 renamed"));
    add(Status::TypeChanged, ki18ncp("@info number of files", "%1 type changed", "%1 type changed"));
    add(Status::Untracked, ki18ncp("@info number of files", "%1 untracked", "%1 untracked"));
    return parts.isEmpty() ? i18nc("@info", "no changes") : parts.join(i18nc("separates counts in a list", ", "));
}
