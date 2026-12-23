#include "features/features.h"

#include "app/commandregistry.h"
#include "views/pathtext.h"
#include "views/refstree.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/listconfirmation.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QMessageBox>

#include <algorithm>

namespace
{
QString branchName(const Worktree &worktree)
{
    const QByteArray prefix = "refs/heads/";
    return QString::fromUtf8(worktree.branch.startsWith(prefix) ? worktree.branch.sliced(prefix.size()) : worktree.branch);
}

/// Says why something can't be done, before anything has been tried.
void explain(MainWindow *window, const QString &text)
{
    auto *box = new QMessageBox(QMessageBox::Information, i18nc("@title:window", "Worktree Not Removed"), text, QMessageBox::Close, window);
    box->setObjectName(QStringLiteral("explanation"));
    box->setOption(QMessageBox::Option::DontUseNativeDialog);
    // Paths and reasons can look like formatted text.
    box->setTextFormat(Qt::PlainText);
    openActionDialog(window, box);
}

QStringList pathTexts(const QList<QByteArray> &paths)
{
    QStringList texts;
    for (const QByteArray &path : paths) {
        texts << pathText(path);
    }
    return texts;
}

ListConfirmation::Items lostCommitList(const QList<Commit> &lost)
{
    ListConfirmation::Items list{
        .name = QStringLiteral("lostCommits"),
        .heading = i18np("%1 commit is on no branch or tag, and will be lost:", "%1 commits are on no branch or tag, and will be lost:", lost.size()),
        .items = {},
    };
    for (const Commit &commit : lost) {
        list.items << i18nc("@item short commit hash, subject", "%1 %2", commit.shortId, commit.subject);
    }
    return list;
}

/// Everything that will be lost, by kind.
QList<ListConfirmation::Items> lossLists(const WorktreeRemoval &removal, const QList<Commit> &lost)
{
    const QList<QByteArray> &repositories = removal.contents.repositories;
    QList<QByteArray> uncommitted;
    for (const ChangedFile &file : removal.status.tracked()) {
        uncommitted << file.path;
    }
    QList<QByteArray> untracked;
    for (const ChangedFile &file : removal.status.unstaged) {
        if (file.status == ChangedFile::Status::Untracked && !(file.path.endsWith('/') && repositories.contains(file.path.chopped(1)))) {
            untracked << file.path;
        }
    }
    return {
        lostCommitList(lost),
        {
            .name = QStringLiteral("uncommittedFiles"),
            .heading = i18np("The uncommitted changes to %1 file will be lost:", "The uncommitted changes to %1 files will be lost:", uncommitted.size()),
            .items = pathTexts(uncommitted),
        },
        {
            .name = QStringLiteral("untrackedFiles"),
            .heading = i18np("%1 untracked file will be lost:", "%1 untracked files will be lost:", untracked.size()),
            .items = pathTexts(untracked),
        },
        {
            .name = QStringLiteral("repositories"),
            .heading = i18np("%1 submodule or other repository will be lost, with any commits, stashes and changes that exist only there:",
                             "%1 submodules or other repositories will be lost, with any commits, stashes and changes that exist only there:",
                             repositories.size()),
            .items = pathTexts(repositories),
        },
        {
            .name = QStringLiteral("uncheckedFiles"),
            .heading = i18np("Git was told not to check %1 file for changes. Any changes will be lost:",
                             "Git was told not to check %1 files for changes. Any changes will be lost:",
                             removal.uncheckedFiles.size()),
            .items = pathTexts(removal.uncheckedFiles),
        },
        {
            .name = QStringLiteral("ignoredFiles"),
            .heading = i18np("%1 ignored file or folder will be lost:", "%1 ignored files or folders will be lost:", removal.ignored.size()),
            .items = pathTexts(removal.ignored),
        },
    };
}

QString consequences(const WorktreeRemoval &removal, const QList<Commit> &lost, bool losesFiles)
{
    const Worktree &worktree = removal.worktree;
    QStringList text{i18n("This deletes the folder %1 with everything in it.", pathText(worktree.path))};
    if (!worktree.branch.isEmpty()) {
        text << i18n("The branch “%1” and its commits stay.", branchName(worktree));
    } else if (lost.isEmpty()) {
        text << i18n("HEAD is detached there at %1. All its commits stay, because they are on a branch or tag.", worktree.shortCommit);
    } else {
        text << i18n("HEAD is detached there at %1, so no branch keeps its commits.", worktree.shortCommit);
    }
    if (removal.isOperationUnfinished) {
        text << i18n("A merge, rebase, cherry-pick, revert or bisect is unfinished there. It can’t be continued afterwards.");
    }
    if (removal.hasChangesSetAside) {
        text << i18n("The uncommitted changes that Git set aside when that began will be lost.");
    }
    if (!losesFiles && !removal.hasChangesSetAside) {
        text << i18n("There are no uncommitted changes or ignored files in it.");
    }
    return text.join(QLatin1Char('\n'));
}

/// Finds the commits that would be lost with these worktrees.
void withLostCommits(MainWindow *window, const QString &failure, const QList<Worktree> &worktrees, const std::function<void(const QList<Commit> &)> &then)
{
    const QStringList detached = detachedCommits(worktrees);
    if (detached.isEmpty()) {
        then({});
        return;
    }
    window->actions()->prepare<QList<Commit>>(
        failure,
        [detached](const Repository &repository, const auto &done) {
            return repository.loadCommitsOnNoRef(detached, done);
        },
        then);
}

void confirmRemoval(MainWindow *window, const QString &failure, const WorktreeRemoval &removal, const QList<Commit> &lost)
{
    const QList<ListConfirmation::Items> lists = lossLists(removal, lost);
    const bool losesFiles = std::ranges::any_of(lists.sliced(1), [](const ListConfirmation::Items &list) {
        return !list.items.isEmpty();
    });
    confirmLists(window,
                 {
                     .title = i18nc("@title:window", "Remove Worktree"),
                     .question = i18n("Remove the worktree “%1”?", pathText(removal.worktree.name())),
                     .consequences = consequences(removal, lost, losesFiles),
                     .lists = lists,
                     .button = i18nc("@action:button", "Remove Worktree"),
                     .icon = QStringLiteral("edit-delete"),
                 },
                 [=] {
                     window->actions()->run(failure, [=](const Repository &repository, const auto &done) {
                         repository.removeWorktree(removal, lost, done);
                     });
                 });
}

void confirmCleanUp(MainWindow *window, const QList<Worktree> &missing)
{
    const QString failure = i18n("The missing worktrees could not be cleaned up.");
    withLostCommits(window, failure, missing, [=](const QList<Commit> &lost) {
        QStringList items;
        for (const Worktree &worktree : missing) {
            const QString path = pathText(worktree.path);
            items << (worktree.branch.isEmpty() ? i18nc("@item path of a worktree, short commit hash", "%1 (detached at %2)", path, worktree.shortCommit)
                                                : i18nc("@item path of a worktree, its branch", "%1 (branch %2)", path, branchName(worktree)));
        }
        confirmLists(window,
                     {
                         .title = i18nc("@title:window", "Clean Up Missing Worktrees"),
                         .question = i18np("Remove the entry of %1 worktree whose folder is missing?",
                                           "Remove the entries of %1 worktrees whose folders are missing?",
                                           missing.size()),
                         .consequences = i18n("Branches and their commits stay. What Git still has only for these worktrees will be lost: changes that were "
                                              "staged, unfinished merges or rebases, and commits in submodules that were never pushed.\n"
                                              "If a folder is only on a drive that isn’t connected now, cancel and connect it first."),
                         .lists = {{
                                       .name = QStringLiteral("missingWorktrees"),
                                       .heading = i18nc("@label list of worktrees", "Folders that are missing:"),
                                       .items = items,
                                   },
                                   lostCommitList(lost)},
                         .button = i18nc("@action:button", "Clean Up"),
                         .icon = QStringLiteral("edit-clear-all"),
                     },
                     [=] {
                         window->actions()->run(failure, [=](const Repository &repository, const auto &done) {
                             repository.removeMissingWorktrees(missing, lost, done);
                         });
                     });
    });
}

/// Reads the worktrees again, because the left panel only shows how they were at the last refresh.
void withWorktrees(MainWindow *window, const QString &failure, const std::function<void(const QList<Worktree> &)> &then)
{
    window->actions()->prepare<QList<Worktree>>(
        failure,
        [](const Repository &repository, const auto &done) {
            return repository.loadWorktrees(done);
        },
        then);
}

/// Why it can't be removed, or empty.
QString findObstacle(const Worktree &worktree, const QList<Worktree> &all)
{
    const QString path = pathText(worktree.path);
    if (worktree.isMain || worktree.isOpen) {
        return i18n("%1 is the main worktree or the one that is open, so it can’t be removed.", path);
    }
    if (worktree.isLocked) {
        const QString advice = i18n("If you are sure that it isn’t needed, unlock it first with “git worktree unlock”.");
        return (worktree.lockReason.isEmpty() ? i18n("%1 is locked, so it can’t be removed. No reason was given.", path)
                                              : i18n("%1 is locked, so it can’t be removed. The reason given is:\n%2", path, worktree.lockReason))
            + QStringLiteral("\n\n") + advice;
    }
    if (worktree.isPrunable && !worktree.isMissing) {
        return i18n("%1 is no longer connected to the repository, so Git can’t tell what would be lost.\n\nTo connect it again, use “git worktree "
                    "repair”. If you don’t need the folder, delete it yourself, and then clean up missing worktrees.",
                    path);
    }
    if (const QList<Worktree> inside = worktreesInside(worktree, all); !inside.isEmpty()) {
        QStringList paths;
        for (const Worktree &other : inside) {
            paths << pathText(other.path);
        }
        return i18n("%1 can’t be removed, because these worktrees are inside its folder and would be deleted too:\n%2", path, paths.join(QLatin1Char('\n')));
    }
    return {};
}

void removeWorktree(MainWindow *window, const QByteArray &path)
{
    const QString failure = i18n("The worktree %1 could not be removed.", pathText(path));
    withWorktrees(window, failure, [=](const QList<Worktree> &all) {
        const auto found = std::ranges::find(all, path, &Worktree::path);
        if (found == all.end()) {
            window->refresh();
            explain(window, i18n("%1 is no longer a worktree of this repository.", pathText(path)));
            return;
        }
        const Worktree worktree = *found;
        if (const QString obstacle = findObstacle(worktree, all); !obstacle.isEmpty()) {
            explain(window, obstacle);
            return;
        }
        if (worktree.isMissing) {
            confirmCleanUp(window, {worktree});
            return;
        }
        window->actions()->prepare<WorktreeRemoval>(
            failure,
            [worktree](const Repository &repository, const auto &done) {
                return repository.loadWorktreeRemoval(worktree, done);
            },
            [=](const WorktreeRemoval &removal) {
                withLostCommits(window, failure, {worktree}, [=](const QList<Commit> &lost) {
                    confirmRemoval(window, failure, removal, lost);
                });
            });
    });
}

void cleanUp(MainWindow *window)
{
    withWorktrees(window, i18n("The missing worktrees could not be cleaned up."), [window](const QList<Worktree> &all) {
        QList<Worktree> missing;
        std::ranges::copy_if(all, std::back_inserter(missing), &Worktree::canBeCleanedUp);
        if (missing.isEmpty()) {
            window->refresh();
            explain(window, i18n("No worktree’s folder is missing any more, except for locked ones."));
            return;
        }
        confirmCleanUp(window, missing);
    });
}
}

void addWorktreeRemoval(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    RefsTree *tree = window->refsTree();
    commands->add({
        .id = QStringLiteral("worktree.remove"),
        .text = i18nc("@action", "&Remove Worktree…"),
        .icon = QStringLiteral("edit-delete"),
        .shortcuts = {},
        .menu = MenuId::Worktree,
        .section = 30,
        .changesRepository = true,
        .run = [window, tree] { removeWorktree(window, tree->selectedWorktree()->path); },
        .isAvailable =
            [tree] {
                const std::optional<Worktree> worktree = tree->selectedWorktree();
                return worktree && !worktree->isMain && !worktree->isOpen;
            },
    });
    commands->add({
        .id = QStringLiteral("worktree.cleanUp"),
        .text = i18nc("@action", "Clean &Up Missing Worktrees…"),
        .icon = QStringLiteral("edit-clear-all"),
        .shortcuts = {},
        .menu = MenuId::Worktree,
        .section = 30,
        .changesRepository = true,
        .run = [window] { cleanUp(window); },
        .isAvailable = [tree] { return std::ranges::any_of(tree->worktrees(), &Worktree::canBeCleanedUp); },
    });
    commands->addToMenu(QStringLiteral("worktree.cleanUp"), MenuId::Commands, 60);
}
