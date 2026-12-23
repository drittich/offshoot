#include "features/features.h"

#include "app/commandregistry.h"
#include "views/commitview.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QTabWidget>

namespace
{
/// Moves to a neighbouring tab, going round at the ends. The focus stays where it is unless it was in the old tab.
void moveThroughTabs(MainWindow *window, int step)
{
    QTabWidget *tabs = window->detailTabs();
    const bool hadFocus = tabs->isAncestorOf(QApplication::focusWidget());
    tabs->setCurrentIndex((tabs->currentIndex() + step + tabs->count()) % tabs->count());
    if (hadFocus) {
        window->showDetailTab(tabs->currentWidget());
    }
}
}

void addLayoutCommands(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    const auto hasRepository = [window] {
        return window->repository() != nullptr;
    };

    QAction *showLeftPanel = commands->add({
        .id = QStringLiteral("view.leftPanel"),
        .text = i18nc("@action", "Show &Left Panel"),
        .icon = QStringLiteral("view-sidetree"),
        .shortcuts = {Qt::CTRL | Qt::ALT | Qt::Key_C},
        .menu = MenuId::View,
        .section = 0,
        .inToolBar = true,
        .run = [window] { window->setLeftPanelShown(!window->isLeftPanelShown()); },
        .isAvailable = hasRepository,
    });
    showLeftPanel->setCheckable(true);
    showLeftPanel->setChecked(window->isLeftPanelShown());
    QObject::connect(window, &MainWindow::leftPanelShownChanged, showLeftPanel, &QAction::setChecked);

    commands->add({
        .id = QStringLiteral("navigate.leftPanel"),
        .text = i18nc("@action", "Go to &Left Panel"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_0},
        .menu = MenuId::Navigate,
        .section = 0,
        .run =
            [window] {
                window->setLeftPanelShown(true);
                window->refsTree()->setFocus(Qt::ShortcutFocusReason);
            },
        .isAvailable = hasRepository,
    });
    commands->add({
        .id = QStringLiteral("navigate.grid"),
        .text = i18nc("@action", "Go to &Commits"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_1},
        .menu = MenuId::Navigate,
        .section = 0,
        .run = [window] { window->revisionGrid()->setFocus(Qt::ShortcutFocusReason); },
        .isAvailable = hasRepository,
    });
    commands->add({
        .id = QStringLiteral("navigate.commitTab"),
        .text = i18nc("@action", "Go to Commit &Details"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_2},
        .menu = MenuId::Navigate,
        .section = 0,
        .run = [window] { window->showDetailTab(window->commitView()); },
        .isAvailable = hasRepository,
    });
    commands->add({
        .id = QStringLiteral("navigate.nextTab"),
        .text = i18nc("@action", "&Next Tab"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_Tab},
        .menu = MenuId::Navigate,
        .section = 10,
        .run = [window] { moveThroughTabs(window, 1); },
        .isAvailable = hasRepository,
    });
    commands->add({
        .id = QStringLiteral("navigate.previousTab"),
        .text = i18nc("@action", "&Previous Tab"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_Tab},
        .menu = MenuId::Navigate,
        .section = 10,
        .run = [window] { moveThroughTabs(window, -1); },
        .isAvailable = hasRepository,
    });
}
