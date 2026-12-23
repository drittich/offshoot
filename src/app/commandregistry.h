#pragma once

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QString>

#include <functional>
#include <utility>

class KActionCollection;
class KMainWindow;
class QAction;
class QKeyEvent;
class QMenu;
class QWidget;

/// Where a command can be placed: first the menu bar's menus, left to right, then the context menus.
/// A menu exists once a command is placed in it.
enum class MenuId {
    None,
    Repository,
    Navigate,
    View,
    Commands,
    Tools,
    Help,
    /// The context menu of the revision grid's commits.
    Commit,
    /// Its "Copy to Clipboard" submenu.
    CopyCommit,
    /// The context menu of the left panel's branches, remote branches, tags and stashes.
    Ref,
    /// The context menu of the left panel's worktrees.
    Worktree,
    /// The context menu of the text and diff viewers.
    Viewer,
    /// The context menu of the Diff tab's changed files.
    ChangedFile,
    /// The context menu of the File tree tab's files and folders.
    TreeFile,
};

/// Everything there is to know about one user action.
struct Command {
    /// Stable identifier such as "repository.open". Shortcuts are stored under it, and tests use it.
    QString id;
    /// Leave out the text and the shortcuts of a command that is listed in app/windowcommands.cpp.
    QString text = {};
    /// What the shortcut editor calls it, if the text only makes sense in its menu.
    QString description = {};
    /// Freedesktop icon name; may be empty.
    QString icon;
    /// The default shortcuts, which the user can change.
    QList<QKeySequence> shortcuts = {};
    /// The panel whose shortcuts these are: they work only while the focus is in it, and there they win
    /// over the same key elsewhere in the window. Null for the whole window.
    QWidget *panel = nullptr;
    MenuId menu = MenuId::None;
    /// Commands in the same menu are ordered by section, with a separator between sections.
    int section = 0;
    bool inToolBar = false;
    /// Whether it changes the repository. It is then unavailable while another such command runs.
    bool changesRepository = false;
    std::function<void()> run;
    /// Whether the command applies now. Always, if not set.
    std::function<bool()> isAvailable;
};

/**
 * Defines each user action of a window once. The menu bar and toolbar fill themselves from it, and
 * context menus use action() so that they share the same text, shortcut and availability.
 */
class CommandRegistry : public QObject
{
    Q_OBJECT

public:
    explicit CommandRegistry(KMainWindow *window);

    QAction *add(const Command &command);
    /// The action of a registered command. The id must exist.
    QAction *action(const QString &id) const;

    /// Makes the shortcuts of a command that has a panel work in another panel too.
    void addPanel(const QString &id, QWidget *panel);

    /// Places a registered command in another menu as well.
    void addToMenu(const QString &id, MenuId menu, int section);

    /// Enables or disables all commands with changesRepository. ActionRunner calls this.
    void setChangesAllowed(bool allowed);
    bool areChangesAllowed() const;

    /// The menu that commands with this id are placed in.
    QMenu *menu(MenuId id);

    /// A command whose shortcuts the user can change.
    struct Configurable {
        QString id;
        /// Its description, or else its text as it was registered, without accelerator.
        QString text;
        /// Where the command was placed first.
        MenuId menu = MenuId::None;
        QList<QKeySequence> defaults;
        /// Empty if the shortcuts work in the whole window.
        QList<QWidget *> panels;
    };
    /// In the order they were registered.
    QList<Configurable> configurableCommands() const;

    /// Re-evaluates every isAvailable. Call it when something they depend on has changed.
    void updateAvailability();

Q_SIGNALS:
    void changesAllowedChanged(bool allowed);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void applyShortcuts();
    void attachToPanel(QAction *action, QWidget *panel);
    QAction *panelAction(QWidget *focused, const QKeyEvent &event) const;
    QMenu *createMenu(MenuId id);
    void placeInMenu(QAction *action, QMenu *target, int newSection);

    KMainWindow *m_window;
    KActionCollection *m_actions;
    /// The text and menu of each command as it was registered.
    QList<Configurable> m_registered;
    QHash<QAction *, std::function<bool()>> m_availability;
    QHash<MenuId, QMenu *> m_menus;
    /// The section of each entry of each menu, including separators.
    QHash<std::pair<const QMenu *, const QAction *>, int> m_sections;
    bool m_changesAllowed = true;
    QMultiHash<QWidget *, QAction *> m_panelActions;
};
