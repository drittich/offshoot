#include "features/features.h"

#include "app/commandregistry.h"
#include "views/commitview.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>
#include <QTabWidget>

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
}
