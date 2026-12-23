#include "features/features.h"

#include "app/commandregistry.h"
#include "views/operationnotice.h"
#include "views/revisiongrid.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

namespace
{
QString describe(ApplyMode mode, const Commit &commit)
{
    return mode == ApplyMode::Revert ? i18n("“%1” was reverted.", commit.subject) : i18n("“%1” was cherry-picked.", commit.subject);
}

/// @p mainline is the number of the parent to compare a merge commit with, or 0 for other commits.
void apply(MainWindow *window, ApplyMode mode, const Commit &commit, int mainline)
{
    window->actions()->runWithResult<ApplyResult>(
        mode == ApplyMode::Revert ? i18n("“%1” could not be reverted.", commit.subject) : i18n("“%1” could not be cherry-picked.", commit.subject),
        [=](const Repository &repository, const auto &done) {
            repository.applyCommit(mode, commit.id, mainline, done);
        },
        [=](const ApplyResult &result) {
            if (result.hasConflicts) {
                return; // The notice about the unfinished operation explains it.
            }
            window->showSuccess(describe(mode, commit));
        });
}
}

void addCherryPick(MainWindow *window)
{
    const auto isPossible = [window] {
        return window->repository() && window->repository()->hasWorkTree() && !window->head().commit.isEmpty() && window->revisionGrid()->selectedCommit()
            && window->operationNotice()->operation().kind == Operation::Kind::None;
    };
    window->commands()->add({
        .id = QStringLiteral("commit.cherryPick"),
        .text = i18nc("@action", "Cherr&y-Pick"),
        .icon = QStringLiteral("vcs-commit-cherry-pick"),
        .shortcuts = {},
        .menu = MenuId::Commit,
        .section = 25,
        .changesRepository = true,
        .run = [window] { apply(window, ApplyMode::CherryPick, *window->revisionGrid()->selectedCommit(), 0); },
        // The current commit's changes are always there already.
        .isAvailable = [=] { return isPossible() && window->revisionGrid()->selectedCommit()->id != window->head().commit; },
    });
    window->commands()->add({
        .id = QStringLiteral("commit.revert"),
        .text = i18nc("@action", "Re&vert"),
        .icon = QStringLiteral("edit-undo"),
        .shortcuts = {},
        .menu = MenuId::Commit,
        .section = 25,
        .changesRepository = true,
        .run = [window] { apply(window, ApplyMode::Revert, *window->revisionGrid()->selectedCommit(), 0); },
        .isAvailable = isPossible,
    });
}
