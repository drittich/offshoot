#include "features/features.h"

#include "app/commandregistry.h"
#include "views/diffpanel.h"
#include "views/filetree.h"
#include "views/filterbar.h"
#include "views/filterdialog.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>
#include <QInputDialog>
#include <QTabWidget>

#include <functional>

namespace
{
void editFilter(MainWindow *window)
{
    RevisionGrid *grid = window->revisionGrid();
    auto *dialog = new FilterDialog(grid->filter(), window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(dialog, &QDialog::accepted, grid, [dialog, grid] {
        grid->setFilter(dialog->filter());
    });
    dialog->open();
}

void chooseBranches(MainWindow *window)
{
    auto *dialog = new QInputDialog(window);
    dialog->setObjectName(QStringLiteral("branchFilterDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(i18nc("@title:window", "Branches Matching"));
    dialog->setLabelText(i18n("Show branches whose names contain any of these, separated by spaces.\nWith * or ?, such as feature/*, the whole name must match."));
    dialog->setTextValue(window->revisionGrid()->filter().branchPattern);
    QObject::connect(dialog, &QInputDialog::textValueSelected, window, [window](const QString &text) {
        HistoryFilter filter = window->revisionGrid()->filter();
        filter.branchPattern = text.simplified();
        filter.branches = filter.branchPattern.isEmpty() ? HistoryFilter::Branches::All : HistoryFilter::Branches::Matching;
        window->revisionGrid()->setFilter(filter);
    });
    dialog->open();
}

/// Adds the commands that choose branches and hide refs. Each has a check mark that follows the filter.
void addViewCommands(MainWindow *window)
{
    using Branches = HistoryFilter::Branches;
    CommandRegistry *commands = window->commands();
    RevisionGrid *grid = window->revisionGrid();
    const auto hasRepository = [window] {
        return window->repository() != nullptr;
    };
    const auto addChecked = [=](const Command &command, const std::function<bool(const HistoryFilter &)> &isChecked) {
        QAction *action = commands->add(command);
        action->setCheckable(true);
        const auto update = [=] {
            action->setChecked(isChecked(grid->filter()));
        };
        update();
        QObject::connect(grid, &RevisionGrid::filterChanged, action, update);
        // Triggering it flips the mark, even if the filter then stays as it was.
        QObject::connect(action, &QAction::triggered, action, update);
    };
    const auto show = [grid](Branches branches) {
        HistoryFilter filter = grid->filter();
        filter.branches = branches;
        filter.branchPattern.clear();
        grid->setFilter(filter);
    };

    addChecked(
        {
            .id = QStringLiteral("grid.allBranches"),
            .text = i18nc("@action", "&All Branches"),
            .icon = {},
            .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_A},
            .panel = grid,
            .menu = MenuId::View,
            .section = 20,
            .run = [show] { show(Branches::All); },
            .isAvailable = hasRepository,
        },
        [](const HistoryFilter &filter) {
            return filter.branches == Branches::All;
        });
    addChecked(
        {
            .id = QStringLiteral("grid.currentBranch"),
            .text = i18nc("@action", "C&urrent Branch Only"),
            .icon = {},
            .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_U},
            .panel = grid,
            .menu = MenuId::View,
            .section = 20,
            .run = [show] { show(Branches::Current); },
            .isAvailable = hasRepository,
        },
        [](const HistoryFilter &filter) {
            return filter.branches == Branches::Current;
        });
    addChecked(
        {
            .id = QStringLiteral("grid.matchingBranches"),
            .text = i18nc("@action", "Branches &Matching…"),
            .icon = {},
            .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_T},
            .panel = grid,
            .menu = MenuId::View,
            .section = 20,
            .run = [window] { chooseBranches(window); },
            .isAvailable = hasRepository,
        },
        [](const HistoryFilter &filter) {
            return filter.branches == Branches::Matching;
        });
    addChecked(
        {
            .id = QStringLiteral("grid.remoteBranches"),
            .text = i18nc("@action", "Show &Remote Branches"),
            .icon = {},
            .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_R},
            .panel = grid,
            .menu = MenuId::View,
            .section = 30,
            .run =
                [grid] {
                    HistoryFilter filter = grid->filter();
                    filter.showsRemoteBranches = !filter.showsRemoteBranches;
                    grid->setFilter(filter);
                },
            .isAvailable = hasRepository,
        },
        &HistoryFilter::showsRemoteBranches);
    addChecked(
        {
            .id = QStringLiteral("grid.tags"),
            .text = i18nc("@action", "Show &Tags"),
            .icon = {},
            .shortcuts = {Qt::CTRL | Qt::ALT | Qt::Key_T},
            .panel = grid,
            .menu = MenuId::View,
            .section = 30,
            .run =
                [grid] {
                    HistoryFilter filter = grid->filter();
                    filter.showsTags = !filter.showsTags;
                    grid->setFilter(filter);
                },
            .isAvailable = hasRepository,
        },
        &HistoryFilter::showsTags);
}

/// Adds the command that shows only the commits that changed the file selected in the Diff or File tree tab.
void addFileFilter(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    FileList *changedFiles = window->diffPanel()->fileList();
    FileTree *tree = window->fileTree();
    const auto selectedPath = [window, changedFiles, tree] {
        if (window->detailTabs()->currentWidget() == tree) {
            return tree->selectedFile().value_or(TreeFile()).path;
        }
        return changedFiles->selectedFile().value_or(FileList::Entry()).file.path;
    };
    const QString id = QStringLiteral("file.filterGrid");
    commands->add({
        .id = id,
        .text = i18nc("@action", "&Filter Commits by This File"),
        .icon = QStringLiteral("view-filter"),
        .shortcuts = {Qt::Key_F},
        .panel = changedFiles,
        .menu = MenuId::ChangedFile,
        .section = 50,
        .run =
            [window, selectedPath] {
                HistoryFilter filter = window->revisionGrid()->filter();
                filter.path = selectedPath();
                window->revisionGrid()->setFilter(filter);
            },
        .isAvailable = [selectedPath] { return !selectedPath().isEmpty(); },
    });
    commands->addPanel(id, tree);
    commands->addToMenu(id, MenuId::TreeFile, 50);
}
}

void addGridFilters(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    RevisionGrid *grid = window->revisionGrid();

    commands->add({
        .id = QStringLiteral("grid.filter"),
        .text = i18nc("@action", "&Filter Commits…"),
        .icon = QStringLiteral("view-filter"),
        .shortcuts = {Qt::CTRL | Qt::Key_I},
        .panel = grid,
        .menu = MenuId::View,
        .section = 10,
        .inToolBar = true,
        .run = [window] { editFilter(window); },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
    QAction *clearFilter = commands->add({
        .id = QStringLiteral("grid.clearFilter"),
        .text = i18nc("@action", "&Clear Filter"),
        .icon = QStringLiteral("edit-clear-all"),
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_I},
        .panel = grid,
        .menu = MenuId::View,
        .section = 10,
        .run = [grid] { grid->setFilter({}); },
        .isAvailable = [grid] { return grid->filter().isActive(); },
    });
    commands->add({
        .id = QStringLiteral("grid.clearPathFilter"),
        .text = i18nc("@action", "Clear &Path Filter"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_H},
        .panel = grid,
        .menu = MenuId::View,
        .section = 10,
        .run =
            [grid] {
                HistoryFilter filter = grid->filter();
                filter.path.clear();
                grid->setFilter(filter);
            },
        .isAvailable = [grid] { return !grid->filter().path.isEmpty(); },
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
    addViewCommands(window);
    addFileFilter(window);
    QObject::connect(grid, &RevisionGrid::filterChanged, commands, &CommandRegistry::updateAvailability);
}
