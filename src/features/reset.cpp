#include "features/features.h"

#include "app/commandregistry.h"
#include "views/revisiongrid.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"
#include "windows/resetdialog.h"

#include <KLocalizedString>

#include <QAction>

#include <algorithm>

namespace
{
QString failureText(const ResetEffects &effects)
{
    return effects.head.isDetached() ? i18n("HEAD could not be reset.") : i18n("The branch “%1” could not be reset.", effects.head.branch);
}

void reset(MainWindow *window, const ResetEffects &effects, ResetMode mode)
{
    window->actions()->run(failureText(effects), [=](const Repository &repository, const auto &done) {
        repository.reset(mode, effects.target.id, effects.head, effects.discarded, done);
    });
}

/// Says exactly what a hard reset loses. The dialog before it has listed the same in full.
void confirmHardReset(MainWindow *window, const ResetEffects &effects)
{
    const bool isDetached = effects.head.isDetached();
    QStringList consequences;
    if (!effects.discarded.files.isEmpty()) {
        consequences << i18np("The uncommitted contents of %1 file will be lost for good.",
                              "The uncommitted contents of %1 files will be lost for good.",
                              effects.discarded.files.size());
    }
    if (!effects.lost.isEmpty()) {
        consequences << (isDetached ? i18np("%1 commit is on no branch or tag, and will be lost.",
                                            "%1 commits are on no branch or tag, and will be lost.",
                                            effects.lost.size())
                                    : i18np("%1 commit is on no other branch or tag, and will be lost.",
                                            "%1 commits are on no other branch or tag, and will be lost.",
                                            effects.lost.size()));
    }
    if (consequences.isEmpty()) {
        consequences << i18n("No uncommitted changes and no commits will be lost.");
    }
    QStringList items = discardedFileNames(effects);
    for (const Commit &commit : effects.lost) {
        items << i18nc("@item short commit hash, subject", "%1 %2", commit.shortId, commit.subject);
    }
    const QString target = effects.target.shortId;
    confirmAction(window,
                  {
                      .question = isDetached ? i18n("Hard reset the detached HEAD to %1? No branch is moved.", target)
                                             : i18n("Hard reset the branch “%1” to %2?", effects.head.branch, target),
                      .consequences = consequences.join(QLatin1Char('\n')),
                      .items = items,
                      .button = i18nc("@action:button", "Hard Reset"),
                      .icon = QStringLiteral("edit-undo"),
                  },
                  [=] {
                      reset(window, effects, ResetMode::Hard);
                  });
}

void askAboutMode(MainWindow *window, const ResetEffects &effects)
{
    auto *dialog = new ResetDialog(effects, window);
    QObject::connect(dialog, &QDialog::accepted, window, [=] {
        if (dialog->mode() == ResetMode::Hard) {
            confirmHardReset(window, effects);
        } else {
            reset(window, effects, dialog->mode());
        }
    });
    openActionDialog(window, dialog);
}

// Each of these reads one part of the effects, then goes on to the next.

void loadUntrackedInTheWay(MainWindow *window, ResetEffects effects)
{
    window->actions()->prepare<QList<ChangedFile>>(
        failureText(effects),
        [=](const Repository &repository, const auto &done) {
            return repository.loadUntrackedInTheWay(effects.target.id, done);
        },
        [=](const QList<ChangedFile> &files) mutable {
            QList<ChangedFile> &discarded = effects.discarded.files;
            for (const ChangedFile &file : files) {
                // One that was removed from the index only has a staged change as well.
                if (!std::ranges::contains(discarded, file.path, &ChangedFile::path)) {
                    discarded.append(file);
                }
            }
            effects.discarded.stamps = window->repository()->stampFiles(discarded);
            askAboutMode(window, effects);
        });
}

void loadDiscarded(MainWindow *window, ResetEffects effects)
{
    window->actions()->prepare<WorkingTreeStatus>(
        failureText(effects),
        [](const Repository &repository, const auto &done) {
            return repository.loadStatus(done);
        },
        [=](const WorkingTreeStatus &status) mutable {
            effects.discarded.files = discardedByReset(status);
            loadUntrackedInTheWay(window, effects);
        });
}

void loadLost(MainWindow *window, ResetEffects effects)
{
    window->actions()->prepare<QList<Commit>>(
        failureText(effects),
        [=](const Repository &repository, const auto &done) {
            const Ref moved{.fullName = effects.head.isDetached() ? effects.head.commit.toLatin1() : "refs/heads/" + effects.head.branch.toUtf8()};
            return repository.loadCommitsOnlyOn(moved, Head{.branch = {}, .commit = effects.target.id, .shortCommit = {}}, done);
        },
        [=](const QList<Commit> &lost) mutable {
            effects.lost = lost;
            loadDiscarded(window, effects);
        });
}

void loadLeaving(MainWindow *window, ResetEffects effects)
{
    window->actions()->prepare<QList<Commit>>(
        failureText(effects),
        [=](const Repository &repository, const auto &done) {
            return repository.loadCommitsBetween(effects.head.commit, effects.target.id, done);
        },
        [=](const QList<Commit> &leaving) mutable {
            effects.leaving = leaving;
            loadLost(window, effects);
        });
}
}

void addReset(MainWindow *window)
{
    QAction *action = window->commands()->add({
        .id = QStringLiteral("commit.reset"),
        .text = i18nc("@action", "Re&set Current Branch to Here…"),
        .icon = QStringLiteral("edit-undo"),
        .shortcuts = {},
        .menu = MenuId::Commit,
        .section = 15,
        .changesRepository = true,
        .run = [=] { loadLeaving(window, {.target = *window->revisionGrid()->selectedCommit(), .head = window->head()}); },
        .isAvailable =
            [=] {
                return window->repository() && window->repository()->hasWorkTree() && !window->head().commit.isEmpty()
                    && window->revisionGrid()->selectedCommit();
            },
    });
    QObject::connect(window, &MainWindow::refreshed, action, [=] {
        action->setText(window->head().isDetached() ? i18nc("@action", "Re&set Detached HEAD to Here…")
                                                    : i18nc("@action", "Re&set Current Branch to Here…"));
    });
}
