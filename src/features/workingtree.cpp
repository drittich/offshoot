#include "features/features.h"

#include "app/commandregistry.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <memory>

namespace
{
void toggleWorkingDirectoryAndHead(MainWindow *window)
{
    RevisionGrid *grid = window->revisionGrid();
    const std::optional<Revision> selected = grid->selectedRevision();
    const QString &head = window->head().commit;
    if (selected && selected->isUncommitted() && !head.isEmpty()) {
        grid->selectRevision(head);
    } else {
        grid->selectRevision(Revision::Kind::WorkingDirectory);
    }
}
}

void addWorkingTree(MainWindow *window)
{
    RevisionGrid *grid = window->revisionGrid();
    const auto reading = std::make_shared<Request>();
    QObject::connect(window, &MainWindow::repositoryChanged, grid, [reading] {
        reading->cancel();
    });
    QObject::connect(window, &MainWindow::refreshed, grid, [=] {
        if (!window->repository()->hasWorkTree()) {
            return;
        }
        *reading = window->repository()->loadStatus([=](const std::expected<WorkingTreeStatus, GitError> &result) {
            if (result) {
                grid->setStatus(*result);
            } else {
                grid->setStatus({}); // Old counts would be misleading.
                window->showError(i18n("The uncommitted changes could not be read."), result.error());
            }
        });
    });

    window->commands()->add({
        .id = QStringLiteral("grid.toggleWorkingDirectory"),
        .text = i18nc("@action", "&Working Directory or HEAD"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_Backslash},
        .panel = grid,
        .menu = MenuId::Navigate,
        .section = 20,
        .run = [window] { toggleWorkingDirectoryAndHead(window); },
        .isAvailable = [window] { return window->repository() && window->repository()->hasWorkTree(); },
    });
}
