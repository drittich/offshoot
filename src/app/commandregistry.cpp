#include "app/commandregistry.h"

#include "app/shortcutsettings.h"
#include "app/windowcommands.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMainWindow>
#include <KToolBar>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QIcon>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QTextEdit>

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
    case MenuId::Help:
        return i18nc("@title:menu", "&Help");
    case MenuId::CopyCommit:
        return i18nc("@title:menu", "Copy to &Clipboard");
    case MenuId::Commit:
    case MenuId::Ref:
    case MenuId::Worktree:
    case MenuId::Viewer:
    case MenuId::ChangedFile:
    case MenuId::TreeFile:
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
    qApp->installEventFilter(this);
    connect(ShortcutSettings::instance(), &ShortcutSettings::changed, this, &CommandRegistry::applyShortcuts);
}

QAction *CommandRegistry::add(const Command &definition)
{
    Command command = definition;
    if (const WindowCommand *listed = command.text.isEmpty() ? findWindowCommand(command.id) : nullptr) {
        command.text = listed->text;
        command.shortcuts = listed->shortcuts;
    }
    Q_ASSERT_X(!m_actions->action(command.id), "CommandRegistry", qPrintable(command.id));

    auto *action = new QAction(QIcon::fromTheme(command.icon), command.text, m_actions);
    connect(action, &QAction::triggered, this, [run = command.run] {
        run();
    });
    m_actions->addAction(command.id, action);
    m_actions->setDefaultShortcuts(action, command.shortcuts);
    action->setShortcuts(ShortcutSettings::shortcuts(command.id, command.shortcuts));
    m_registered.append({.id = command.id, .text = command.description.isEmpty() ? KLocalizedString::removeAcceleratorMarker(command.text) : command.description, .menu = command.menu, .defaults = command.shortcuts, .panels = {}});
    if (command.panel) {
        action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        attachToPanel(action, command.panel);
    } else {
        m_window->addAction(action);
    }

    std::function<bool()> isAvailable = command.isAvailable;
    if (command.changesRepository) {
        isAvailable = [this, applies = command.isAvailable] {
            return m_changesAllowed && (!applies || applies());
        };
    }
    if (isAvailable) {
        m_availability.insert(action, isAvailable);
        action->setEnabled(isAvailable());
    }
    if (command.menu != MenuId::None) {
        placeInMenu(action, menu(command.menu), command.section);
    }
    if (command.inToolBar) {
        m_window->toolBar()->addAction(action);
    }
    return action;
}

QList<CommandRegistry::Configurable> CommandRegistry::configurableCommands() const
{
    QList<Configurable> commands;
    for (Configurable command : m_registered) {
        QAction *action = m_actions->action(command.id);
        if (KActionCollection::isShortcutsConfigurable(action)) {
            command.panels = m_panelActions.keys(action);
            commands << command;
        }
    }
    return commands;
}

void CommandRegistry::applyShortcuts()
{
    for (const Configurable &command : std::as_const(m_registered)) {
        m_actions->action(command.id)->setShortcuts(ShortcutSettings::shortcuts(command.id, command.defaults));
    }
}

void CommandRegistry::attachToPanel(QAction *action, QWidget *panel)
{
    panel->addAction(action);
    m_panelActions.insert(panel, action);
    connect(panel, &QObject::destroyed, this, [this, panel] {
        m_panelActions.remove(panel);
    });
}

void CommandRegistry::addPanel(const QString &id, QWidget *panel)
{
    attachToPanel(action(id), panel);
}

QAction *CommandRegistry::action(const QString &id) const
{
    QAction *action = m_actions->action(id);
    Q_ASSERT_X(action, "CommandRegistry", qPrintable(id));
    return action;
}

void CommandRegistry::addToMenu(const QString &id, MenuId menuId, int section)
{
    placeInMenu(action(id), menu(menuId), section);
}

void CommandRegistry::setChangesAllowed(bool allowed)
{
    m_changesAllowed = allowed;
    updateAvailability();
    Q_EMIT changesAllowedChanged(allowed);
}

bool CommandRegistry::areChangesAllowed() const
{
    return m_changesAllowed;
}

void CommandRegistry::updateAvailability()
{
    for (const auto &[action, isAvailable] : m_availability.asKeyValueRange()) {
        action->setEnabled(isAvailable());
    }
}

namespace
{
/// Whether the widget uses keys for editing text. It then gets each key first.
bool isTextField(const QWidget *widget)
{
    if (const auto *line = qobject_cast<const QLineEdit *>(widget)) {
        return !line->isReadOnly();
    }
    if (const auto *text = qobject_cast<const QTextEdit *>(widget)) {
        return !text->isReadOnly();
    }
    if (const auto *text = qobject_cast<const QPlainTextEdit *>(widget)) {
        return !text->isReadOnly();
    }
    if (const auto *combo = qobject_cast<const QComboBox *>(widget)) {
        return combo->isEditable();
    }
    return qobject_cast<const QAbstractSpinBox *>(widget);
}

bool matches(const QKeyEvent &event, const QList<QKeySequence> &shortcuts)
{
    const Qt::KeyboardModifiers modifiers = event.modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
    const auto key = Qt::Key(event.key());
    if (shortcuts.contains(QKeySequence(modifiers | key))) {
        return true;
    }
    // Shift may only have been needed to type the symbol, as with Ctrl++.
    const bool symbol = key < Qt::Key_Escape && !QChar::isLetter(uint(key)) && key != Qt::Key_Space;
    return symbol && (modifiers & Qt::ShiftModifier) && shortcuts.contains(QKeySequence((modifiers & ~Qt::ShiftModifier) | key));
}
}

QAction *CommandRegistry::panelAction(QWidget *focused, const QKeyEvent &event) const
{
    for (QWidget *widget = focused; widget && widget != m_window; widget = widget->isWindow() ? nullptr : widget->parentWidget()) {
        const auto [begin, end] = m_panelActions.equal_range(widget);
        for (auto it = begin; it != end; ++it) {
            if (matches(event, it.value()->shortcuts())) {
                return it.value();
            }
        }
    }
    return nullptr;
}

/**
 * Gives panels priority. Left to itself, Qt would find a key used by both a panel and the window
 * ambiguous and run neither.
 *
 * Qt first offers each key to the focused widget and its parents as a ShortcutOverride. Accepting that
 * keeps Qt's own shortcuts out of it, and the key press that follows runs the command. A text field is
 * passed over, so it can claim what it uses for editing before the offer reaches its parent.
 */
bool CommandRegistry::eventFilter(QObject *watched, QEvent *event)
{
    if ((event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress) || m_panelActions.isEmpty() || !watched->isWidgetType()) {
        return false;
    }
    auto *widget = static_cast<QWidget *>(watched);
    if (isTextField(widget) || QApplication::activePopupWidget()) {
        return false;
    }
    auto *keyEvent = static_cast<QKeyEvent *>(event);
    QAction *action = panelAction(widget, *keyEvent);
    if (!action) {
        return false;
    }
    keyEvent->accept();
    if (event->type() == QEvent::KeyPress && (!keyEvent->isAutoRepeat() || action->autoRepeat())) {
        action->trigger(); // Does nothing if the command isn't available.
    }
    return true;
}

QMenu *CommandRegistry::menu(MenuId id)
{
    if (QMenu *existing = m_menus.value(id)) {
        return existing;
    }
    QMenu *created = createMenu(id);
    m_menus.insert(id, created);
    return created;
}

QMenu *CommandRegistry::createMenu(MenuId id)
{
    static const QHash<MenuId, QString> contextMenuNames{
        {MenuId::Commit, QStringLiteral("commitMenu")},
        {MenuId::Ref, QStringLiteral("refMenu")},
        {MenuId::Worktree, QStringLiteral("worktreeMenu")},
        {MenuId::Viewer, QStringLiteral("viewerMenu")},
        {MenuId::ChangedFile, QStringLiteral("changedFileMenu")},
        {MenuId::TreeFile, QStringLiteral("treeFileMenu")},
    };
    if (const QString name = contextMenuNames.value(id); !name.isEmpty()) {
        auto *contextMenu = new QMenu(m_window);
        contextMenu->setObjectName(name);
        return contextMenu;
    }
    if (id == MenuId::CopyCommit) {
        auto *submenu = new QMenu(menuTitle(id), menu(MenuId::Commit));
        submenu->setObjectName(QStringLiteral("copyCommitMenu"));
        submenu->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
        placeInMenu(submenu->menuAction(), menu(MenuId::Commit), 100);
        return submenu;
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
    return menu;
}

void CommandRegistry::placeInMenu(QAction *action, QMenu *target, int newSection)
{
    const auto setSection = [this, target](const QAction *entry, int section) {
        m_sections.insert({target, entry}, section);
    };
    setSection(action, newSection);

    // Each section after the first starts with a separator that belongs to it.
    QAction *before = nullptr;
    bool sectionExists = false;
    const QList<QAction *> existing = target->actions();
    for (QAction *other : existing) {
        const int section = m_sections.value({target, other});
        if (section > newSection) {
            before = other;
            break;
        }
        sectionExists = sectionExists || section == newSection;
    }
    target->insertAction(before, action);
    if (sectionExists || existing.isEmpty()) {
        return;
    }
    if (before && !before->isSeparator()) {
        // The new section goes first, so the one that was first now needs a separator.
        setSection(target->insertSeparator(before), m_sections.value({target, before}));
    } else {
        setSection(target->insertSeparator(action), newSection);
    }
}
