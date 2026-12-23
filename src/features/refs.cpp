#include "features/features.h"

#include "app/commandregistry.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QMenu>

void addRefs(MainWindow *window)
{
    RefsTree *tree = window->refsTree();
    RevisionGrid *grid = window->revisionGrid();

    QObject::connect(window, &MainWindow::repositoryChanged, tree, &RefsTree::clear);
    QObject::connect(window, &MainWindow::refreshed, tree, [window, tree] {
        tree->load(window->repository());
    });
    QObject::connect(tree, &RefsTree::loaded, grid, &RevisionGrid::setRefs);
    QObject::connect(tree, &RefsTree::loaded, window->commands(), &CommandRegistry::updateAvailability);
    QObject::connect(tree, &RefsTree::selectedRefChanged, window->commands(), &CommandRegistry::updateAvailability);
    QObject::connect(tree, &RefsTree::contextMenuRequested, window, [window, tree](const QPoint &position) {
        QMenu *menu = window->commands()->menu(tree->selectedWorktree() ? MenuId::Worktree : MenuId::Ref);
        if (!menu->isEmpty()) {
            menu->popup(position);
        }
    });
    QObject::connect(tree, &RefsTree::commitChosen, grid, &RevisionGrid::selectCommit);
    QObject::connect(tree, &RefsTree::loadFailed, window, [window](const GitError &error) {
        window->showError(i18n("The branches and tags could not be read."), error);
    });
    QObject::connect(tree, &RefsTree::worktreesFailed, window, [window](const GitError &error) {
        window->showError(i18n("The worktrees could not be read."), error);
    });

    window->commands()->add({
        .id = QStringLiteral("refs.search"),
        .text = i18nc("@action", "Search Branches and Tags"),
        .icon = QStringLiteral("edit-find"),
        .shortcuts = {Qt::Key_F3},
        .panel = tree,
        .run = [tree] { tree->startSearch(); },
        .isAvailable = {},
    });
}
