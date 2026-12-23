#include "features/features.h"

#include "app/commandregistry.h"
#include "views/refstree.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>

void addOpenWorktree(MainWindow *window)
{
    const RefsTree *tree = window->refsTree();

    QAction *open = window->commands()->add({
        .id = QStringLiteral("worktree.open"),
        .text = i18nc("@action", "&Open Worktree"),
        .icon = QStringLiteral("document-open-folder"),
        .shortcuts = {Qt::Key_Return, Qt::Key_Enter},
        // Only the rows: Enter in the search field must not open whatever is selected.
        .panel = tree->focusProxy(),
        .menu = MenuId::Worktree,
        .section = 0,
        .run = [=] { window->openWorktree(*tree->selectedWorktree()); },
        .isAvailable =
            [=] {
                // A missing folder is explained when the user tries.
                const std::optional<Worktree> worktree = tree->selectedWorktree();
                return worktree && !worktree->isOpen && !worktree->isBare;
            },
    });
    QObject::connect(tree, &RefsTree::worktreeDoubleClicked, open, &QAction::trigger);
}
