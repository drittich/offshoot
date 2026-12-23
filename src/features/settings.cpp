#include "features/features.h"

#include "app/commandregistry.h"
#include "app/windowcommands.h"
#include "views/diffpanel.h"
#include "views/filetree.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"
#include "windows/settingsdialog.h"

#include <KLocalizedString>

namespace
{
QString mainGroup(const MainWindow *window, const CommandRegistry::Configurable &command)
{
    // The commands in the left panel's menus act on what is selected there, wherever their keys work.
    if (command.menu == MenuId::Ref || command.menu == MenuId::Worktree) {
        return i18nc("@title:group", "Left panel");
    }
    if (command.panels.isEmpty()) {
        return i18nc("@title:group", "Main window");
    }
    const auto isIn = [&command](QWidget *panel) {
        return command.panels.contains(panel);
    };
    if (isIn(window->revisionGrid())) {
        return i18nc("@title:group", "Commits");
    }
    if (isIn(window->refsTree())) {
        return i18nc("@title:group", "Left panel");
    }
    if (isIn(window->diffPanel()->fileList()) || isIn(window->fileTree())) {
        return i18nc("@title:group", "File lists");
    }
    return i18nc("@title:group", "Text and diff viewer");
}

QString windowGroup(const QString &scope)
{
    static const QHash<QString, QString> names{
        {WindowScope::all, i18nc("@title:group", "Commit, File History and Resolve Conflicts windows")},
        {WindowScope::commit, i18nc("@title:group", "Commit window")},
        {WindowScope::commitUnstaged, i18nc("@title:group", "Commit window: unstaged files")},
        {WindowScope::commitStaged, i18nc("@title:group", "Commit window: staged files")},
        {WindowScope::commitViewer, i18nc("@title:group", "Commit window: diff")},
        {WindowScope::history, i18nc("@title:group", "File History window")},
        {WindowScope::historyBlame, i18nc("@title:group", "File History window: blame")},
        {WindowScope::conflicts, i18nc("@title:group", "Resolve Conflicts window")},
    };
    return names.value(scope);
}

QList<ShortcutEntry> allShortcuts(const MainWindow *window)
{
    QList<ShortcutEntry> entries;
    const auto add = [&entries](const QString &id, const QString &text, const QString &group, const QList<QKeySequence> &defaults, const QStringList &scopes) {
        entries.append({
            .id = id,
            .text = text,
            .group = group,
            .defaults = defaults,
            .shortcuts = ShortcutSettings::shortcuts(id, defaults),
            .scopes = scopes,
        });
    };
    const QList<CommandRegistry::Configurable> commands = window->commands()->configurableCommands();
    for (const CommandRegistry::Configurable &command : commands) {
        const QString mainWindow = QStringLiteral("mainWindow");
        QStringList scopes = otherScopes(command.id);
        for (const QWidget *panel : command.panels) {
            scopes << mainWindow + QLatin1Char('/') + QString::number(quintptr(panel));
        }
        if (command.panels.isEmpty()) {
            scopes << mainWindow;
        }
        add(command.id, command.text, mainGroup(window, command), command.defaults, scopes);
    }
    for (const WindowCommand &command : windowCommands()) {
        const bool isInAll = command.scope == WindowScope::all;
        const QStringList scopes = isInAll ? QStringList{WindowScope::commit, WindowScope::history, WindowScope::conflicts} : QStringList{command.scope};
        add(command.id, command.description.isEmpty() ? KLocalizedString::removeAcceleratorMarker(command.text) : command.description, windowGroup(command.scope), command.shortcuts, scopes);
    }
    return entries;
}
}

void addSettings(MainWindow *window)
{
    window->commands()->add({
        .id = QStringLiteral("application.settings"),
        .text = i18nc("@action", "&Settings…"),
        .icon = QStringLiteral("configure"),
        .shortcuts = {Qt::CTRL | Qt::Key_Comma},
        .menu = MenuId::Tools,
        .section = 100,
        .run =
            [window] {
                auto *dialog = new SettingsDialog(allShortcuts(window), window);
                dialog->setAttribute(Qt::WA_DeleteOnClose);
                dialog->open();
            },
        .isAvailable = {},
    });
}
