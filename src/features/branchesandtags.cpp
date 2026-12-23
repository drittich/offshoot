#include "app/menutext.h"
#include "features/features.h"
#include "features/push.h"

#include "app/commandregistry.h"
#include "repository/commit.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/checkout.h"
#include "windows/mainwindow.h"
#include "windows/refdialogs.h"

#include <KLocalizedString>

#include <QAction>
#include <QMenu>

#include <algorithm>

namespace
{
void createBranch(MainWindow *window, const RefTarget &target)
{
    auto *dialog = new CreateBranchDialog(target, window->refsTree()->refs().all, window->repository()->hasWorkTree(), window);
    QObject::connect(dialog, &QDialog::accepted, window, [=] {
        const QString name = dialog->name();
        const QString failure = i18n("The branch “%1” could not be created.", name);
        if (dialog->checkOut()) {
            checkOut(window, {.commit = target.commit, .newBranch = name}, name, failure);
            return;
        }
        window->actions()->run(failure, [=](const Repository &repository, const auto &done) {
            repository.createBranch(name, target.commit, done);
        });
    });
    openActionDialog(window, dialog);
}

void createTag(MainWindow *window, const RefTarget &target)
{
    auto *dialog = new CreateTagDialog(target, window->refsTree()->refs().all, window);
    QObject::connect(dialog, &QDialog::accepted, window, [=] {
        const QString name = dialog->name();
        const QString message = dialog->message();
        window->actions()->run(i18n("The tag “%1” could not be created.", name), [=](const Repository &repository, const auto &done) {
            repository.createTag(name, target.commit, message, done);
        });
    });
    openActionDialog(window, dialog);
}

void renameBranch(MainWindow *window, const Ref &branch)
{
    // The branch gives up its own name, so the new one can't clash with that.
    QList<Ref> others = window->refsTree()->refs().all;
    others.removeIf([&branch](const Ref &ref) {
        return ref.fullName == branch.fullName;
    });
    auto *dialog = new RenameBranchDialog(branch, others, window);
    QObject::connect(dialog, &QDialog::accepted, window, [=] {
        const QString name = dialog->name();
        window->actions()->run(i18n("The branch “%1” could not be renamed.", branch.name), [=](const Repository &repository, const auto &done) {
            repository.renameBranch(branch, name, done);
        });
    });
    openActionDialog(window, dialog);
}

void confirmDeletion(MainWindow *window, const Ref &ref, const QString &failure, const QList<Commit> &lost)
{
    const bool isTag = ref.kind == Ref::Kind::Tag;
    QString consequences;
    if (!lost.isEmpty()) {
        consequences = i18np("%1 commit is on no other branch or tag, and will be lost:", "%1 commits are on no other branch or tag, and will be lost:", lost.size());
    } else if (!ref.commit.isEmpty()) {
        consequences = i18n("No commits will be lost.");
    }
    if (ref.isAnnotated) {
        consequences.prepend(i18n("The tag’s own message will be lost.") + QLatin1Char('\n'));
    }
    QStringList items;
    for (const Commit &commit : lost) {
        items << i18nc("@item short commit hash, subject", "%1 %2", commit.shortId, commit.subject);
    }
    confirmAction(window,
                  {
                      .question = isTag ? i18n("Delete the tag “%1”?", ref.name) : i18n("Delete the branch “%1”?", ref.name),
                      .consequences = consequences.trimmed(),
                      .items = items,
                      .button = i18nc("@action:button", "Delete"),
                      .icon = QStringLiteral("edit-delete"),
                  },
                  [=] {
                      window->actions()->run(failure, [=](const Repository &repository, const auto &done) {
                          repository.deleteRef(ref, done);
                      });
                  });
}

void deleteRef(MainWindow *window, const Ref &ref)
{
    const QString failure =
        ref.kind == Ref::Kind::Tag ? i18n("The tag “%1” could not be deleted.", ref.name) : i18n("The branch “%1” could not be deleted.", ref.name);
    if (ref.commit.isEmpty()) {
        confirmDeletion(window, ref, failure, {}); // A tag of a file or folder.
        return;
    }
    window->actions()->prepare<QList<Commit>>(
        failure,
        [=](const Repository &repository, const auto &done) {
            return repository.loadCommitsOnlyOn(ref, window->head(), done);
        },
        [=](const QList<Commit> &lost) {
            confirmDeletion(window, ref, failure, lost);
        });
}

bool canRename(const Ref &ref)
{
    return ref.kind == Ref::Kind::LocalBranch;
}

bool canDelete(const Ref &ref)
{
    return ref.kind == Ref::Kind::Tag || (ref.kind == Ref::Kind::LocalBranch && !ref.isCheckedOut);
}

/// The branches and tags on the selected commit that @p filter accepts.
QList<Ref> selectedCommitRefs(const MainWindow *window, bool (*filter)(const Ref &))
{
    QList<Ref> refs;
    if (const std::optional<Commit> commit = window->revisionGrid()->selectedCommit()) {
        std::ranges::copy_if(window->refsTree()->refs().all, std::back_inserter(refs), [&](const Ref &ref) {
            return ref.commit == commit->id && filter(ref);
        });
    }
    return refs;
}

/// A command for the refs on the grid's selected commit.
struct CommitRefCommand {
    QString id;
    QString text;
    QString icon;
    QKeySequence shortcut;
    QString menuName;
    /// Which refs to list.
    bool (*isListed)(const Ref &);
    /// Which of those the command works on. The others are greyed out.
    bool (*applies)(const Ref &);
    void (*run)(MainWindow *, const Ref &);
};

/// Adds the command with a submenu of refs. Its key acts at once if there is only one to choose.
void addCommitRefCommand(MainWindow *window, const CommitRefCommand &command)
{
    auto *submenu = new QMenu(window);
    submenu->setObjectName(command.menuName);
    QObject::connect(submenu, &QMenu::aboutToShow, window, [=] {
        submenu->clear();
        const QList<Ref> refs = selectedCommitRefs(window, command.isListed);
        for (const Ref &ref : refs) {
            const QString icon = ref.kind == Ref::Kind::Tag ? QStringLiteral("tag") : QStringLiteral("vcs-branch");
            QAction *entry = submenu->addAction(QIcon::fromTheme(icon), menuText(ref.name));
            entry->setEnabled(command.applies(ref));
            QObject::connect(entry, &QAction::triggered, window, [=] {
                command.run(window, ref);
            });
        }
    });
    QAction *action = window->commands()->add({
        .id = command.id,
        .text = command.text,
        .icon = command.icon,
        .shortcuts = {command.shortcut},
        .panel = window->revisionGrid(),
        .menu = MenuId::Commit,
        .section = 30,
        .changesRepository = true,
        .run =
            [=] {
                const QList<Ref> refs = selectedCommitRefs(window, command.applies);
                if (refs.size() == 1) {
                    command.run(window, refs.first());
                } else {
                    submenu->popup(window->revisionGrid()->selectedPosition());
                }
            },
        .isAvailable = [=] { return !selectedCommitRefs(window, command.applies).isEmpty(); },
    });
    action->setMenu(submenu);
}

/// The commit of the left panel's selected ref. A stash's isn't one to build on.
std::optional<RefTarget> selectedRefTarget(const MainWindow *window)
{
    const std::optional<Ref> ref = window->refsTree()->selectedRef();
    if (!ref || ref->kind == Ref::Kind::Stash || ref->commit.isEmpty()) {
        return {};
    }
    return RefTarget{.commit = ref->commit, .shortId = shortCommitId(ref->commit), .description = ref->name};
}

RefTarget selectedCommitTarget(const MainWindow *window)
{
    const Commit commit = *window->revisionGrid()->selectedCommit();
    return {.commit = commit.id, .shortId = commit.shortId, .description = commit.subject};
}

void addCreateCommands(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    const auto hasCommit = [window] {
        return window->revisionGrid()->selectedCommit().has_value();
    };
    commands->add({
        .id = QStringLiteral("branch.create"),
        .text = i18nc("@action", "Create &Branch…"),
        .icon = QStringLiteral("vcs-branch"),
        .shortcuts = {Qt::CTRL | Qt::Key_B},
        .menu = MenuId::Commands,
        .section = 20,
        .changesRepository = true,
        .run = [window] { createBranch(window, selectedCommitTarget(window)); },
        .isAvailable = hasCommit,
    });
    commands->add({
        .id = QStringLiteral("tag.create"),
        .text = i18nc("@action", "Create &Tag…"),
        .icon = QStringLiteral("tag"),
        .shortcuts = {Qt::CTRL | Qt::Key_T},
        .menu = MenuId::Commands,
        .section = 20,
        .changesRepository = true,
        .run = [window] { createTag(window, selectedCommitTarget(window)); },
        .isAvailable = hasCommit,
    });
    commands->addToMenu(QStringLiteral("branch.create"), MenuId::Commit, 20);
    commands->addToMenu(QStringLiteral("tag.create"), MenuId::Commit, 20);
}

/// The left panel's commands work on its own selected ref, which may not have a commit in the grid.
void addRefMenuCommands(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    RefsTree *tree = window->refsTree();
    const auto hasCommit = [window] {
        return selectedRefTarget(window).has_value();
    };
    commands->add({
        .id = QStringLiteral("ref.createBranch"),
        .text = i18nc("@action", "Create &Branch Here…"),
        .icon = QStringLiteral("vcs-branch"),
        .shortcuts = {},
        .menu = MenuId::Ref,
        .section = 20,
        .changesRepository = true,
        .run = [window] { createBranch(window, *selectedRefTarget(window)); },
        .isAvailable = hasCommit,
    });
    commands->add({
        .id = QStringLiteral("ref.createTag"),
        .text = i18nc("@action", "Create &Tag Here…"),
        .icon = QStringLiteral("tag"),
        .shortcuts = {},
        .menu = MenuId::Ref,
        .section = 20,
        .changesRepository = true,
        .run = [window] { createTag(window, *selectedRefTarget(window)); },
        .isAvailable = hasCommit,
    });

    const auto applies = [tree](bool (*filter)(const Ref &)) {
        return [tree, filter] {
            const std::optional<Ref> ref = tree->selectedRef();
            return ref && filter(*ref);
        };
    };
    commands->add({
        .id = QStringLiteral("ref.rename"),
        .text = i18nc("@action", "&Rename…"),
        .icon = QStringLiteral("edit-rename"),
        .shortcuts = {Qt::Key_F2},
        .panel = tree,
        .menu = MenuId::Ref,
        .section = 30,
        .changesRepository = true,
        .run = [window, tree] { renameBranch(window, *tree->selectedRef()); },
        .isAvailable = applies(canRename),
    });
    commands->add({
        .id = QStringLiteral("ref.delete"),
        .text = i18nc("@action", "&Delete…"),
        .icon = QStringLiteral("edit-delete"),
        .shortcuts = {Qt::Key_Delete},
        .panel = tree,
        .menu = MenuId::Ref,
        .section = 30,
        .changesRepository = true,
        .run =
            [window, tree] {
                if (const Ref ref = *tree->selectedRef(); ref.kind == Ref::Kind::RemoteBranch) {
                    deleteRemoteBranch(window, ref);
                } else {
                    deleteRef(window, ref);
                }
            },
        .isAvailable =
            [window, tree] {
                const std::optional<Ref> ref = tree->selectedRef();
                return ref && (canDelete(*ref) || canDeleteRemoteBranch(window, *ref));
            },
    });
}
}

void addBranchAndTagCommands(MainWindow *window)
{
    addCreateCommands(window);
    addRefMenuCommands(window);
    addCommitRefCommand(window,
                        {
                            .id = QStringLiteral("commit.renameBranch"),
                            .text = i18nc("@action", "&Rename Branch"),
                            .icon = QStringLiteral("edit-rename"),
                            .shortcut = Qt::Key_F2,
                            .menuName = QStringLiteral("renameMenu"),
                            .isListed = canRename,
                            .applies = canRename,
                            .run = renameBranch,
                        });
    addCommitRefCommand(window,
                        {
                            .id = QStringLiteral("commit.deleteRef"),
                            .text = i18nc("@action", "&Delete Branch or Tag"),
                            .icon = QStringLiteral("edit-delete"),
                            .shortcut = Qt::Key_Delete,
                            .menuName = QStringLiteral("deleteMenu"),
                            // The current branch is listed, but greyed out.
                            .isListed = [](const Ref &ref) { return ref.kind == Ref::Kind::LocalBranch || ref.kind == Ref::Kind::Tag; },
                            .applies = canDelete,
                            .run = deleteRef,
                        });
}
