#include "repository/confirmedfiles.h"
#include "repository/pathtext.h"

#include <KLocalizedString>

#include <QStringList>

#include <algorithm>

std::optional<GitError> unconfirmedFilesError(const QList<ChangedFile> &files, const FileStamps &stamps, const ConfirmedFiles &confirmed)
{
    QStringList unconfirmed;
    const auto isSameOnDisk = [&](const QByteArray &path) {
        return path.isEmpty() || (confirmed.stamps.contains(path) && confirmed.stamps[path] == stamps[path]);
    };
    for (const ChangedFile &file : files) {
        const auto known = std::ranges::find(confirmed.files, file.path, &ChangedFile::path);
        // An untracked file has nothing in the index, but its path can also have been confirmed as a staged deletion.
        const bool isSame = known != confirmed.files.end() && (file.status == ChangedFile::Status::Untracked || file == *known);
        if (!isSame || !isSameOnDisk(file.path) || !isSameOnDisk(file.oldPath)) {
            unconfirmed << pathText(file.path);
        }
    }
    if (unconfirmed.isEmpty()) {
        return {};
    }
    return GitError{
        .command = {},
        .output = i18n("These files have changed since the confirmation was shown, so nothing was discarded:\n%1", unconfirmed.join(QLatin1Char('\n'))),
    };
}
