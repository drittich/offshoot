#include "features/features.h"

#include "app/commandregistry.h"
#include "views/filterbar.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>

void addGridFilters(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    RevisionGrid *grid = window->revisionGrid();

    QAction *clearFilter = commands->add({
        .id = QStringLiteral("grid.clearFilter"),
        .text = i18nc("@action", "&Clear Filter"),
        .icon = QStringLiteral("edit-clear-all"),
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_I},
        .menu = MenuId::View,
        .section = 10,
        .run = [grid] { grid->setFilter({}); },
        .isAvailable = [grid] { return grid->filter().isActive(); },
    });
    auto *bar = new FilterBar(grid, clearFilter);
    grid->addBar(bar);

    commands->add({
        .id = QStringLiteral("navigate.quickFilter"),
        .text = i18nc("@action", "Go to &Quick Filter"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_E},
        .menu = MenuId::Navigate,
        .section = 0,
        .run = [bar] { bar->focusQuickFilter(); },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
    QObject::connect(grid, &RevisionGrid::filterChanged, commands, &CommandRegistry::updateAvailability);
}
