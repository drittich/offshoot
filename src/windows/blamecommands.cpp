#include "windows/blamecommands.h"

#include "app/commandregistry.h"
#include "views/blameview.h"
#include "windows/secondarywindow.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>

#include <functional>

namespace
{
/// Where these commands are in the text's context menu: above the others.
constexpr int lineSection = -20;
constexpr int optionsSection = -10;

struct Option {
    QString id;
    const char *setting;
    bool BlameOptions::*value;
};

KConfigGroup settings()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("Blame"));
}
}

void addBlameCommands(SecondaryWindow *window, BlameView *view)
{
    CommandRegistry *commands = window->commands();
    QMenu *menu = commands->menu(MenuId::Viewer);
    QList<QAction *> actions;
    const auto add = [&](const Command &command) {
        actions << commands->add(command);
        return actions.last();
    };

    QAction *previous = add({
        .id = QStringLiteral("blame.previous"),
        .icon = QStringLiteral("go-previous"),
        .panel = view,
        .menu = MenuId::Viewer,
        .section = lineSection,
        .run = [view] { view->showPrevious(); },
        .isAvailable = [view] { return view->hasPrevious(); },
    });
    QAction *back = add({
        .id = QStringLiteral("blame.back"),
        .icon = QStringLiteral("edit-undo"),
        .panel = view,
        .menu = MenuId::Viewer,
        .section = lineSection,
        .run = [view] { view->goBack(); },
        .isAvailable = [view] { return view->canGoBack(); },
    });
    add({
        .id = QStringLiteral("blame.showCommit"),
        .icon = QStringLiteral("vcs-commit"),
        .panel = view,
        .menu = MenuId::Viewer,
        .section = lineSection,
        .run = [window, view] { window->showInMainWindow(view->currentCommit()); },
        .isAvailable = [view] { return !view->currentCommit().isEmpty(); },
    });
    view->toolBar()->addAction(previous);
    view->toolBar()->addAction(back);

    auto *optionsButton = new QToolButton;
    optionsButton->setObjectName(QStringLiteral("blameOptions"));
    optionsButton->setText(i18nc("@action:button", "Options"));
    optionsButton->setIcon(QIcon::fromTheme(QStringLiteral("configure")));
    optionsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    optionsButton->setPopupMode(QToolButton::InstantPopup);
    auto *optionsMenu = new QMenu(optionsButton);
    optionsMenu->setObjectName(QStringLiteral("blameOptionsMenu"));
    optionsButton->setMenu(optionsMenu);
    view->toolBar()->addWidget(optionsButton);

    BlameOptions options;
    for (const Option &option : {
             Option{QStringLiteral("blame.ignoreWhitespace"), "IgnoreWhitespace", &BlameOptions::ignoreWhitespace},
             Option{QStringLiteral("blame.detectMoved"), "DetectMoved", &BlameOptions::detectMoved},
             Option{QStringLiteral("blame.detectCopied"), "DetectCopied", &BlameOptions::detectCopied},
         }) {
        options.*option.value = settings().readEntry(option.setting, options.*option.value);
        QAction *action = add({
            .id = option.id,
            .icon = {},
            .panel = view,
            .menu = MenuId::Viewer,
            .section = optionsSection,
            .run =
                [view, option] {
                    BlameOptions changed = view->options();
                    changed.*option.value = !(changed.*option.value);
                    settings().writeEntry(option.setting, changed.*option.value);
                    view->setOptions(changed);
                },
            .isAvailable = {},
        });
        action->setCheckable(true);
        action->setChecked(options.*option.value);
        optionsMenu->addAction(action);
    }
    view->setOptions(options);

    // The menu is shared by all text views of the window.
    QObject::connect(menu, &QMenu::aboutToShow, view, [view, actions] {
        for (QAction *action : actions) {
            action->setVisible(view->isVisible());
        }
    });
    QObject::connect(menu, &QMenu::aboutToHide, view, [actions] {
        for (QAction *action : actions) {
            action->setVisible(true);
        }
    });
    QObject::connect(view, &BlameView::stateChanged, commands, [commands, previous] {
        commands->updateAvailability();
        previous->setToolTip(previous->isEnabled() ? i18n("Show the file as it was before this line’s commit.") : i18n("This line has no earlier version."));
    });
}
