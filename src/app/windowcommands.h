#pragma once

#include <QKeySequence>
#include <QList>
#include <QString>
#include <QStringList>

/**
 * The names and default shortcuts of the commands of windows that aren't always open, such as the Commit window.
 *
 * They are listed here so that their shortcuts can be changed while the window is closed. The windows register them with
 * CommandRegistry::add() by id, without a text or shortcuts. The commands of the main window aren't listed, because it always exists.
 */
struct WindowCommand {
    QString id;
    QString text;
    QList<QKeySequence> shortcuts;
    /// The window or panel in which the shortcuts work: one of the names in WindowScope.
    QString scope;
    /// What the shortcut editor calls it, if the text isn't clear by itself.
    QString description = {};
};

/// Names for the places where a shortcut can work. The same key can't be used twice in one of them. The panel's name follows
/// that of its window.
namespace WindowScope
{
inline const QString commit = QStringLiteral("commitWindow");
inline const QString commitUnstaged = QStringLiteral("commitWindow/unstaged");
inline const QString commitStaged = QStringLiteral("commitWindow/staged");
inline const QString commitViewer = QStringLiteral("commitWindow/viewer");
inline const QString history = QStringLiteral("fileHistoryWindow");
inline const QString historyDiff = QStringLiteral("fileHistoryWindow/diff");
inline const QString historyBlame = QStringLiteral("fileHistoryWindow/blame");
inline const QString historyViewer = QStringLiteral("fileHistoryWindow/viewer");
inline const QString conflicts = QStringLiteral("conflictWindow");
inline const QString conflictsViewer = QStringLiteral("conflictWindow/viewer");
/// Each of these windows.
inline const QString all = QStringLiteral("windows");
}

const QList<WindowCommand> &windowCommands();
/// The command listed with this id, or null.
const WindowCommand *findWindowCommand(const QString &id);

/// The places in these windows that also have a command of the main window. Empty for most commands.
QStringList otherScopes(const QString &mainWindowCommand);
