#include "features/features.h"

#include "app/commandregistry.h"
#include "repository/pathtext.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/checkout.h"
#include "windows/checkoutdialogs.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>

#include <algorithm>
#include <memory>

namespace
{
QString failureText(const QString &name)
{
    // Not "could not be checked out": a hook can fail after Git has switched.
    return i18n("Checking out “%1” failed.", name);
}

void explainWorktree(MainWindow *window, const Ref &branch, const Worktree &worktree)
{
    auto *box = new QMessageBox(QMessageBox::Information,
                                i18nc("@title:window", "Branch in Use"),
                                i18n("“%1” is checked out in another worktree.", branch.name),
                                QMessageBox::Ok,
                                window);
    box->setObjectName(QStringLiteral("worktreeExplanation"));
    box->setTextFormat(Qt::PlainText);
    box->setInformativeText(i18n("It is in use in:\n%1\n\nGit allows a branch in only one worktree at a time. You can open that worktree instead, or check "
                                 "out the commit itself or a new branch here.",
                                 pathText(worktree.path)));
    box->setDefaultButton(QMessageBox::Ok);
    box->setEscapeButton(QMessageBox::Ok);
    QPushButton *open = box->addButton(i18nc("@action:button", "Open That Worktree"), QMessageBox::ActionRole);
    open->setObjectName(QStringLiteral("openWorktreeButton"));
    open->setIcon(QIcon::fromTheme(QStringLiteral("document-open-folder")));
    QObject::connect(open, &QPushButton::clicked, window, [=] {
        window->openWorktree(worktree);
    });
    openActionDialog(window, box);
}

void checkOutLocalBranch(MainWindow *window, const Ref &branch)
{
    const auto proceed = [=] {
        checkOut(window, {.commit = branch.commit, .branch = branch.fullName}, branch.name, failureText(branch.name));
    };
    if (!branch.isCheckedOut) {
        proceed();
        return;
    }
    window->actions()->prepare<std::optional<Worktree>>(
        failureText(branch.name),
        [=](const Repository &repository, const auto &done) {
            return repository.loadWorktreeOf(branch, done);
        },
        [=](const std::optional<Worktree> &worktree) {
            if (!worktree) {
                proceed(); // The other working tree has moved on since the last refresh.
            } else {
                explainWorktree(window, branch, *worktree);
            }
        });
}

void checkOutRemoteBranch(MainWindow *window, const Ref &remoteBranch)
{
    const Refs &refs = window->refsTree()->refs();
    auto *dialog = new RemoteBranchDialog(remoteBranch, refs.nameOnRemote(remoteBranch), refs.all, window);
    QObject::connect(dialog, &QDialog::accepted, window, [=] {
        if (const std::optional<Ref> existing = dialog->existingBranch()) {
            checkOutLocalBranch(window, *existing);
            return;
        }
        const QString name = dialog->name();
        checkOut(window, {.commit = remoteBranch.commit, .newBranch = name, .upstream = remoteBranch.fullName}, name, failureText(name));
    });
    openActionDialog(window, dialog);
}

/// @p name is a tag, or the commit's short id.
void checkOutDetached(MainWindow *window, const QString &commit, const QString &name)
{
    auto *box = new QMessageBox(QMessageBox::Information,
                                i18nc("@title:window", "Check Out Commit"),
                                i18n("Check out “%1” without a branch?", name),
                                QMessageBox::Cancel,
                                window);
    box->setObjectName(QStringLiteral("detachedDialog"));
    box->setTextFormat(Qt::PlainText);
    box->setInformativeText(i18n("Your files will be as they were in this commit, so you can look at them, build or test. Git calls this a detached HEAD: no "
                                 "branch is checked out.\n\nCommits you make then are on no branch, and are easily lost once you check out something else. To "
                                 "keep them, create a branch."));
    QPushButton *accept = box->addButton(i18nc("@action:button", "Check Out"), QMessageBox::AcceptRole);
    accept->setObjectName(QStringLiteral("acceptButton"));
    box->setDefaultButton(accept);
    QObject::connect(accept, &QPushButton::clicked, window, [=] {
        checkOut(window, {.commit = commit}, name, failureText(name));
    });
    openActionDialog(window, box);
}

void checkOutRef(MainWindow *window, const Ref &ref)
{
    switch (ref.kind) {
    case Ref::Kind::LocalBranch:
        checkOutLocalBranch(window, ref);
        break;
    case Ref::Kind::RemoteBranch:
        checkOutRemoteBranch(window, ref);
        break;
    case Ref::Kind::Tag:
        checkOutDetached(window, ref.commit, ref.name);
        break;
    case Ref::Kind::Stash:
        break;
    }
}

bool isBranch(const Ref &ref)
{
    return ref.kind == Ref::Kind::LocalBranch || ref.kind == Ref::Kind::RemoteBranch;
}

bool hasWorkTree(const MainWindow *window)
{
    return window->repository() && window->repository()->hasWorkTree();
}

/// Lists the branches at the selected commit in the commit menu, each time it opens.
void addBranchEntries(MainWindow *window, QAction *before)
{
    CommandRegistry *commands = window->commands();
    QMenu *menu = commands->menu(MenuId::Commit);
    const auto entries = std::make_shared<QList<QAction *>>();
    QObject::connect(menu, &QMenu::aboutToShow, window, [=] {
        qDeleteAll(*entries);
        entries->clear();
        const std::optional<Commit> commit = window->revisionGrid()->selectedCommit();
        if (!commit) {
            return;
        }
        // Also covers that another change may be running.
        const bool isAvailable = commands->action(QStringLiteral("branch.checkOut"))->isEnabled();
        for (const Ref &ref : window->refsTree()->refs().all) {
            if (!isBranch(ref) || ref.commit != commit->id) {
                continue;
            }
            QString name = ref.name;
            name.replace(QLatin1Char('&'), QLatin1String("&&"));
            // A remote branch leads to a dialog first.
            const QString text = ref.kind == Ref::Kind::RemoteBranch ? i18nc("@action", "Check Out “%1”…", name) : i18nc("@action", "Check Out “%1”", name);
            auto *entry = new QAction(QIcon::fromTheme(QStringLiteral("vcs-branch")), text, menu);
            entry->setEnabled(isAvailable && !ref.isCurrent);
            QObject::connect(entry, &QAction::triggered, window, [=] {
                checkOutRef(window, ref);
            });
            menu->insertAction(before, entry);
            entries->append(entry);
        }
    });
}
}

void addCheckout(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    RefsTree *tree = window->refsTree();

    commands->add({
        .id = QStringLiteral("branch.checkOut"),
        .text = i18nc("@action", "Check &Out Branch…"),
        .icon = QStringLiteral("vcs-branch"),
        .shortcuts = {Qt::CTRL | Qt::Key_Period},
        .menu = MenuId::Commands,
        .section = 10,
        .changesRepository = true,
        .run =
            [=] {
                auto *dialog = new CheckoutDialog(tree->refs().all, window);
                QObject::connect(dialog, &QDialog::accepted, window, [=] {
                    checkOutRef(window, *dialog->branch());
                });
                openActionDialog(window, dialog);
            },
        .isAvailable = [=] { return hasWorkTree(window) && std::ranges::any_of(tree->refs().all, isBranch); },
    });

    QAction *detached = commands->add({
        .id = QStringLiteral("commit.checkOut"),
        .text = i18nc("@action", "Check &Out This Commit (Detached)…"),
        .icon = QStringLiteral("vcs-commit"),
        .shortcuts = {},
        .menu = MenuId::Commit,
        .section = 10,
        .changesRepository = true,
        .run =
            [=] {
                const Commit commit = *window->revisionGrid()->selectedCommit();
                checkOutDetached(window, commit.id, commit.shortId);
            },
        .isAvailable =
            [=] {
                const std::optional<Commit> commit = window->revisionGrid()->selectedCommit();
                const bool isThere = commit && window->head().isDetached() && window->head().commit == commit->id;
                return hasWorkTree(window) && commit && !isThere;
            },
    });
    addBranchEntries(window, detached);

    QAction *checkOutSelected = commands->add({
        .id = QStringLiteral("ref.checkOut"),
        .text = i18nc("@action", "Check &Out"),
        .icon = QStringLiteral("vcs-branch"),
        .shortcuts = {},
        .menu = MenuId::Ref,
        .section = 10,
        .changesRepository = true,
        .run = [=] { checkOutRef(window, *tree->selectedRef()); },
        .isAvailable =
            [=] {
                const std::optional<Ref> ref = tree->selectedRef();
                return hasWorkTree(window) && ref && !ref->isCurrent && ref->kind != Ref::Kind::Stash && !ref->commit.isEmpty();
            },
    });
    QObject::connect(tree, &RefsTree::refDoubleClicked, checkOutSelected, [=] {
        // A tag or stash is for looking at, so double-clicking one only goes to its commit.
        if (isBranch(*tree->selectedRef())) {
            checkOutSelected->trigger();
        }
    });
}
