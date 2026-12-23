#include "repository/confirmedfiles.h"

#include <KLocalizedString>

#include <QStringList>

#include <algorithm>

std::optional<GitError> unconfirmedFilesError(const QList<ChangedFile> &files, const QList<ChangedFile> &confirmed)
{
    QStringList unconfirmed;
    for (const ChangedFile &file : files) {
        if (!std::ranges::contains(confirmed, file.path, &ChangedFile::path)) {
            unconfirmed << QString::fromUtf8(file.path);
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
