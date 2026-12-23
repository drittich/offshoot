#include "features/features.h"

#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

void addRefs(MainWindow *window)
{
    RefsTree *tree = window->refsTree();
    RevisionGrid *grid = window->revisionGrid();

    QObject::connect(window, &MainWindow::repositoryChanged, tree, &RefsTree::clear);
    QObject::connect(window, &MainWindow::refreshed, tree, [window, tree] {
        tree->load(window->repository());
    });
    QObject::connect(tree, &RefsTree::loaded, grid, &RevisionGrid::setRefs);
    QObject::connect(tree, &RefsTree::commitChosen, grid, &RevisionGrid::selectCommit);
    QObject::connect(tree, &RefsTree::loadFailed, window, [window](const GitError &error) {
        window->showError(i18n("The branches and tags could not be read."), error);
    });
}
