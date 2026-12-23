#include "app/windowcommands.h"

#include <KLocalizedString>

#include <algorithm>

const QList<WindowCommand> &windowCommands()
{
    using namespace Qt::StringLiterals;
    using namespace WindowScope;
    static const QList<WindowCommand> commands{
        {u"window.close"_s, i18nc("@action", "&Close Window"), {Qt::CTRL | Qt::Key_W}, all},

        {u"commitWindow.goToUnstaged"_s, i18nc("@action", "Go to Unstaged Files"), {Qt::CTRL | Qt::Key_1}, commit},
        {u"commitWindow.goToDiff"_s, i18nc("@action", "Go to Diff"), {Qt::CTRL | Qt::Key_2}, commit},
        {u"commitWindow.goToStaged"_s, i18nc("@action", "Go to Staged Files"), {Qt::CTRL | Qt::Key_3}, commit},
        {u"commitWindow.goToMessage"_s, i18nc("@action", "Go to Message"), {Qt::CTRL | Qt::Key_4}, commit},
        {u"commitWindow.nextFile"_s, i18nc("@action", "Next File"), {Qt::CTRL | Qt::Key_N}, commit},
        {u"commitWindow.previousFile"_s, i18nc("@action", "Previous File"), {Qt::CTRL | Qt::Key_P}, commit},
        {u"commitWindow.stageAll"_s, i18nc("@action", "Stage &All"), {Qt::CTRL | Qt::Key_S}, commit},
        {u"commitWindow.unstageAll"_s, i18nc("@action", "U&nstage All"), {}, commit},
        {u"commitWindow.ignore"_s, i18nc("@action", "Add to .&gitignore"), {}, commit},
        {u"commitWindow.commit"_s, i18nc("@action", "&Commit"), {Qt::CTRL | Qt::Key_Return, Qt::CTRL | Qt::Key_Enter}, commit},
        {u"commitWindow.commitAndPush"_s, i18nc("@action", "Commit && &Push"), {}, commit},
        {u"commitWindow.recentMessages"_s, i18nc("@action", "&Recent Messages…"), {}, commit},
        {u"commitWindow.refresh"_s, i18nc("@action", "&Refresh"), {Qt::Key_F5}, commit},
        {u"commitWindow.stage"_s, i18nc("@action", "&Stage"), {Qt::Key_S}, commitUnstaged},
        {u"commitWindow.discard"_s, i18nc("@action", "&Discard Changes…"), {Qt::Key_R}, commitUnstaged},
        {u"commitWindow.unstage"_s, i18nc("@action", "&Unstage"), {Qt::Key_U}, commitStaged},
        {u"commitWindow.stageLines"_s, i18nc("@action", "&Stage Lines"), {Qt::Key_S}, commitViewer},
        {u"commitWindow.unstageLines"_s, i18nc("@action", "&Unstage Lines"), {Qt::Key_U}, commitViewer},
        {u"commitWindow.discardLines"_s, i18nc("@action", "Disca&rd Lines…"), {Qt::Key_R}, commitViewer},
        {u"commitWindow.stageHunk"_s, i18nc("@action", "Stage Hunk"), {Qt::SHIFT | Qt::Key_S}, commitViewer},
        {u"commitWindow.unstageHunk"_s, i18nc("@action", "Unstage Hunk"), {Qt::SHIFT | Qt::Key_U}, commitViewer},
        {u"commitWindow.discardHunk"_s, i18nc("@action", "Discard Hunk…"), {Qt::SHIFT | Qt::Key_R}, commitViewer},

        {u"fileHistory.goToGrid"_s, i18nc("@action", "Go to Commits"), {Qt::CTRL | Qt::Key_1}, history},
        {u"fileHistory.goToCommit"_s, i18nc("@action", "Go to Commit Details"), {Qt::CTRL | Qt::Key_2}, history},
        {u"fileHistory.goToDiff"_s, i18nc("@action", "Go to Diff"), {Qt::CTRL | Qt::Key_3}, history},
        {u"fileHistory.goToView"_s, i18nc("@action", "Go to View"), {Qt::CTRL | Qt::Key_4}, history},
        {u"fileHistory.goToBlame"_s, i18nc("@action", "Go to Blame"), {Qt::CTRL | Qt::Key_5}, history},
        {u"fileHistory.nextTab"_s, i18nc("@action", "Next Tab"), {Qt::CTRL | Qt::Key_Tab}, history},
        {u"fileHistory.previousTab"_s, i18nc("@action", "Previous Tab"), {Qt::CTRL | Qt::SHIFT | Qt::Key_Tab}, history},
        {u"fileHistory.blameWorkingDirectory"_s, i18nc("@option:check", "Working Directory"), {}, history, i18nc("@action", "Blame Working Directory")},
        {u"fileHistory.refresh"_s, i18nc("@action", "Refresh"), {Qt::Key_F5}, history},
        {u"blame.previous"_s, i18nc("@action", "Blame &Previous Revision"), {Qt::Key_B}, historyBlame},
        {u"blame.back"_s, i18nc("@action", "Bac&k"), {Qt::ALT | Qt::Key_Left}, historyBlame},
        {u"blame.showCommit"_s, i18nc("@action", "Show Commit in &Main Window"), {Qt::Key_Return, Qt::Key_Enter}, historyBlame},
        {u"blame.ignoreWhitespace"_s, i18nc("@option:check", "&Ignore Whitespace Changes"), {}, historyBlame},
        {u"blame.detectMoved"_s, i18nc("@option:check", "&Detect Lines Moved within the File"), {}, historyBlame},
        {u"blame.detectCopied"_s, i18nc("@option:check", "Detect Lines Moved or Copied from &Other Files"), {}, historyBlame},

        {u"conflictWindow.mergeTool"_s, i18nc("@action", "Open in &Merge Tool"), {}, conflicts},
        {u"conflictWindow.useOurs"_s, i18nc("@action", "Use the Current Version…"), {}, conflicts},
        {u"conflictWindow.useTheirs"_s, i18nc("@action", "Use the Other Version…"), {}, conflicts},
        {u"conflictWindow.markResolved"_s, i18nc("@action", "Mark as &Resolved"), {}, conflicts},
        {u"conflictWindow.refresh"_s, i18nc("@action", "&Refresh"), {Qt::Key_F5}, conflicts},
    };
    return commands;
}

const WindowCommand *findWindowCommand(const QString &id)
{
    const QList<WindowCommand> &commands = windowCommands();
    const auto found = std::ranges::find(commands, id, &WindowCommand::id);
    return found == commands.end() ? nullptr : &*found;
}

QStringList otherScopes(const QString &mainWindowCommand)
{
    using namespace Qt::StringLiterals;
    using namespace WindowScope;
    if (mainWindowCommand.startsWith("viewer."_L1)) {
        return {commitViewer, historyViewer, conflictsViewer};
    }
    // The commands of FileTools.
    if (QStringList{u"file.difftool"_s, u"file.edit"_s, u"file.openTemporary"_s, u"file.saveAs"_s}.contains(mainWindowCommand)) {
        return {commitUnstaged, commitStaged, historyDiff};
    }
    return {};
}
