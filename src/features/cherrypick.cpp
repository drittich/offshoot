#include "features/features.h"

#include "app/commandregistry.h"
#include "views/operationnotice.h"
#include "views/revisiongrid.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainlinedialog.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

namespace
{
QString describe(ApplyMode mode, const Commit &commit, const ApplyResult &result)
{
    const bool isRevert = mode == ApplyMode::Revert;
    if (result.emptyCommits > 0) {
        return isRevert ? i18n("There is nothing left to undo of “%1”, so no commit was created.", commit.subject)
                        : i18n("“%1” would change nothing here, so no commit was created.", commit.subject);
    }
    return isRevert ? i18n("“%1” was reverted.", commit.subject) : i18n("“%1” was cherry-picked.", commit.subject);
}

/// @p mainline is the number of the parent to compare a merge commit with, or 0 for other commits. HEAD has to be as in @p head still.
void apply(MainWindow *window, ApplyMode mode, const Commit &commit, int mainline, const Head &head)
{
    window->actions()->runWithResult<ApplyResult>(
        mode == ApplyMode::Revert ? i18n("“%1” could not be reverted.", commit.subject) : i18n("“%1” could not be cherry-picked.", commit.subject),
        [=](const Repository &repository, const auto &done) {
            repository.applyCommit(mode, commit.id, mainline, head, done);
        },
        [=](const ApplyResult &result) {
            // The notice about the unfinished operation explains conflicts.
            if (!result.hasConflicts) {
                window->showSuccess(describe(mode, commit, result));
            }
        });
}

/// Applies the selected commit, asking for the parent first if it is a merge.
void applySelected(MainWindow *window, ApplyMode mode)
{
    const Commit commit = *window->revisionGrid()->selectedCommit();
    const Head head = window->head();
    if (commit.parents.size() < 2) {
        apply(window, mode, commit, 0, head);
        return;
    }
    window->actions()->prepare<QList<Commit>>(
        i18n("The parents of “%1” could not be read.", commit.subject),
        [commit](const Repository &repository, const auto &done) {
            return repository.loadParents(commit, done);
        },
        [=](const QList<Commit> &parents) {
            auto *dialog = new MainlineDialog(mode, commit, parents, window);
            QObject::connect(dialog, &QDialog::accepted, window, [=] {
                apply(window, mode, commit, dialog->mainline(), head);
            });
            openActionDialog(window, dialog);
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
        .run = [window] { applySelected(window, ApplyMode::CherryPick); },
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
        .run = [window] { applySelected(window, ApplyMode::Revert); },
        .isAvailable = isPossible,
    });
}
