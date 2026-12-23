#include "features/features.h"

#include "app/commandregistry.h"
#include "repository/commit.h"
#include "repository/pathtext.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/createworktreedialog.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <algorithm>

namespace
{
void createWorktree(MainWindow *window, const WorktreeSource &source)
{
    // The left panel may not know yet what other worktrees have checked out.
    window->actions()->prepare<QList<Worktree>>(
        i18n("The worktrees could not be read."),
        [](const Repository &repository, const auto &done) {
            return repository.loadWorktrees(done);
        },
        [=](const QList<Worktree> &worktrees) {
            auto *dialog = new CreateWorktreeDialog(source, window->refsTree()->refs().all, worktrees, window->repository()->root(), window);
            QObject::connect(dialog, &QDialog::accepted, window, [=] {
                const QByteArray path = dialog->path();
                const CheckoutTarget target = dialog->target();
                const bool opens = dialog->opensWorktree();
                // Not "could not be created": a hook can fail after Git has created it.
                window->actions()->runWithResult<Worktree>(
                    i18n("Creating the worktree “%1” failed.", pathText(path)),
                    [=](const Repository &repository, const auto &done) {
                        repository.createWorktree(path, target, done);
                    },
                    [=](const Worktree &worktree) {
                        if (opens) {
                            window->openWorktree(worktree);
                        } else {
                            window->showSuccess(i18n("The worktree was created in %1", pathText(worktree.path)));
                        }
                    });
            });
            openActionDialog(window, dialog);
        });
}

/// The local branches at a commit, or with this name.
template<typename Filter>
QList<Ref> localBranches(const MainWindow *window, const Filter &filter)
{
    QList<Ref> branches;
    std::ranges::copy_if(window->refsTree()->refs().all, std::back_inserter(branches), [&filter](const Ref &ref) {
        return ref.kind == Ref::Kind::LocalBranch && filter(ref);
    });
    return branches;
}

WorktreeSource sourceAt(const MainWindow *window, const QString &commit, const QString &shortId, const QString &name)
{
    return {
        .name = name,
        .commit = commit,
        .shortId = shortId,
        .branches = localBranches(window, [&commit](const Ref &branch) { return branch.commit == commit; }),
    };
}

/// The commit selected in the grid.
std::optional<WorktreeSource> selectedCommit(const MainWindow *window)
{
    const std::optional<Commit> commit = window->revisionGrid()->selectedCommit();
    if (!commit) {
        return {};
    }
    return sourceAt(window, commit->id, commit->shortId, i18nc("@info short commit hash, subject", "%1 %2", commit->shortId, commit->subject));
}

/// The branch or tag selected in the left panel. A stash's commit isn't one to work on.
std::optional<WorktreeSource> selectedRef(const MainWindow *window)
{
    const std::optional<Ref> ref = window->refsTree()->selectedRef();
    if (!ref || ref->kind == Ref::Kind::Stash || ref->commit.isEmpty()) {
        return {};
    }
    WorktreeSource source = sourceAt(window, ref->commit, shortCommitId(ref->commit), ref->name);
    if (ref->kind == Ref::Kind::LocalBranch) {
        source.branches = {*ref};
        source.prefersExisting = true;
    } else if (ref->kind == Ref::Kind::RemoteBranch) {
        const QString name = window->refsTree()->refs().nameOnRemote(*ref);
        source.remoteBranch = ref;
        source.branches = localBranches(window, [&name](const Ref &branch) {
            return branch.name == name;
        });
        source.prefersExisting = true;
        if (source.branches.isEmpty()) {
            source.newBranch = name;
        }
    }
    return source;
}

/// What the worktree selected in the left panel has checked out, or else this one.
std::optional<WorktreeSource> selectedWorktree(const MainWindow *window)
{
    const std::optional<Worktree> worktree = window->refsTree()->selectedWorktree();
    const QString commit = worktree && !worktree->commit.isEmpty() ? worktree->commit : window->head().commit;
    if (commit.isEmpty()) {
        return {};
    }
    const QString shortId = shortCommitId(commit);
    return sourceAt(window, commit, shortId, shortId);
}

void addCommand(MainWindow *window, const QString &id, MenuId menu, int section, const QString &description, std::optional<WorktreeSource> (*source)(const MainWindow *))
{
    window->commands()->add({
        .id = id,
        .text = i18nc("@action", "Create &Worktree…"),
        .description = description,
        .icon = QStringLiteral("folder-new"),
        .shortcuts = {},
        .menu = menu,
        .section = section,
        .changesRepository = true,
        .run = [=] { createWorktree(window, *source(window)); },
        .isAvailable = [=] { return source(window).has_value(); },
    });
}
}

void addCreateWorktree(MainWindow *window)
{
    addCommand(window, QStringLiteral("commit.createWorktree"), MenuId::Commit, 20, i18nc("@action", "Create Worktree from Commit…"), selectedCommit);
    window->commands()->addToMenu(QStringLiteral("commit.createWorktree"), MenuId::Commands, 20);
    addCommand(window, QStringLiteral("ref.createWorktree"), MenuId::Ref, 20, i18nc("@action", "Create Worktree from Branch or Tag…"), selectedRef);
    addCommand(window, QStringLiteral("worktree.create"), MenuId::Worktree, 10, i18nc("@action", "Create Worktree from Worktree…"), selectedWorktree);
}
