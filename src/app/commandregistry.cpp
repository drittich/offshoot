#include "app/commandregistry.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMainWindow>
#include <KToolBar>

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QMenuBar>

namespace
{
QString menuTitle(MenuId id)
{
    switch (id) {
    case MenuId::Repository:
        return i18nc("@title:menu", "&Repository");
    case MenuId::Navigate:
        return i18nc("@title:menu", "&Navigate");
    case MenuId::View:
        return i18nc("@title:menu", "&View");
    case MenuId::Commands:
        return i18nc("@title:menu", "&Commands");
    case MenuId::Tools:
        return i18nc("@title:menu", "&Tools");
    case MenuId::None:
        break;
    }
    Q_UNREACHABLE_RETURN({});
}
}

CommandRegistry::CommandRegistry(KMainWindow *window)
    : QObject(window)
    , m_window(window)
    , m_actions(new KActionCollection(this))
{
    m_actions->addAssociatedWidget(window);
}

QAction *CommandRegistry::add(const Command &command)
{
    Q_ASSERT_X(!m_actions->action(command.id), "CommandRegistry", qPrintable(command.id));

    auto *action = new QAction(QIcon::fromTheme(command.icon), command.text, m_actions);
    connect(action, &QAction::triggered, this, [run = command.run] {
        run();
    });
    m_actions->addAction(command.id, action);
    m_actions->setDefaultShortcuts(action, command.shortcuts);

    if (command.isAvailable) {
        m_availability.insert(action, command.isAvailable);
        action->setEnabled(command.isAvailable());
    }
    if (command.menu != MenuId::None) {
        placeInMenu(action, command);
    }
    if (command.inToolBar) {
        m_window->toolBar()->addAction(action);
    }
    return action;
}

QAction *CommandRegistry::action(const QString &id) const
{
    QAction *action = m_actions->action(id);
    Q_ASSERT_X(action, "CommandRegistry", qPrintable(id));
    return action;
}

void CommandRegistry::updateAvailability()
{
    for (const auto &[action, isAvailable] : m_availability.asKeyValueRange()) {
        action->setEnabled(isAvailable());
    }
}

QMenu *CommandRegistry::menu(MenuId id)
{
    if (QMenu *existing = m_menus.value(id)) {
        return existing;
    }
    // Insert before the first existing menu that belongs further right.
    QAction *before = nullptr;
    const QList<QAction *> menuBarActions = m_window->menuBar()->actions();
    for (QAction *action : menuBarActions) {
        if (m_menus.key(action->menu(), MenuId::None) > id) {
            before = action;
            break;
        }
    }
    auto *menu = new QMenu(menuTitle(id), m_window);
    m_window->menuBar()->insertMenu(before, menu);
    m_menus.insert(id, menu);
    return menu;
}

void CommandRegistry::placeInMenu(QAction *action, const Command &command)
{
    QMenu *target = menu(command.menu);
    action->setData(command.section);

    // Each section after the first starts with a separator carrying the section's number.
    QAction *before = nullptr;
    bool sectionExists = false;
    const QList<QAction *> existing = target->actions();
    for (QAction *other : existing) {
        const int section = other->data().toInt();
        if (section > command.section) {
            before = other;
            break;
        }
        sectionExists = sectionExists || section == command.section;
    }
    target->insertAction(before, action);
    if (sectionExists || existing.isEmpty()) {
        return;
    }
    if (before && !before->isSeparator()) {
        // The new section goes first, so the one that was first now needs a separator.
        target->insertSeparator(before)->setData(before->data());
    } else {
        target->insertSeparator(action)->setData(command.section);
    }
}
