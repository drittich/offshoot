#include "features/features.h"

#include "app/commandregistry.h"
#include "views/operationnotice.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"
#include "windows/rebasedialog.h"

#include <KLocalizedString>

namespace
{
/// The branch or tag at a commit, or else its abbreviated id.
QString nameOf(const MainWindow *window, const Commit &commit)
{
    const QList<Ref> refs = window->refsTree()->refs().all;
    for (const Ref &ref : refs) {
        if (ref.commit == commit.id && ref.kind != Ref::Kind::Stash) {
            return i18nc("name of a branch or tag", "“%1”", ref.name);
        }
    }
    return commit.shortId;
}

/// What the user is about to rebase.
struct Rebase {
    Head head;
    Commit onto;
    /// How messages call it.
    QString ontoName;
    RebasePlan plan = {};
};

QString failureText(const Rebase &rebase)
{
    return i18n("“%1” could not be rebased onto %2.", rebase.head.branch, rebase.ontoName);
}

void start(MainWindow *window, const Rebase &rebase)
{
    window->actions()->runWithResult<RebaseOutcome>(
        failureText(rebase),
        [=](const Repository &repository, const auto &done) {
            repository.rebase(rebase.head, rebase.onto.id, done);
        },
        [=](const RebaseOutcome &outcome) {
            if (outcome.isFinished) { // Otherwise the notice about the unfinished operation explains it.
                window->showSuccess(i18n("“%1” was rebased onto %2.", rebase.head.branch, rebase.ontoName));
            }
        });
}

void showPreview(MainWindow *window, const Rebase &rebase)
{
    auto *dialog = new RebaseDialog(rebase.head.branch, rebase.onto, rebase.plan, window);
    QObject::connect(dialog, &QDialog::accepted, window, [=] {
        start(window, rebase);
    });
    openActionDialog(window, dialog);
}

// Each of these reads one part of the plan, then goes on to the next.

void loadUncommitted(MainWindow *window, Rebase rebase)
{
    window->actions()->prepare<WorkingTreeStatus>(
        failureText(rebase),
        [](const Repository &repository, const auto &done) {
            return repository.loadStatus(done);
        },
        [=](const WorkingTreeStatus &status) mutable {
            rebase.plan.uncommitted = status.tracked();
            // Git doesn't mind these.
            rebase.plan.uncommitted.removeIf([](const ChangedFile &file) {
                return file.oldMode == ChangedFile::submoduleMode && file.newMode == ChangedFile::submoduleMode;
            });
            showPreview(window, rebase);
        });
}

void loadPlan(MainWindow *window, Rebase rebase)
{
    window->actions()->prepare<RebasePlan>(
        failureText(rebase),
        [=](const Repository &repository, const auto &done) {
            return repository.loadRebasePlan(rebase.head, rebase.onto.id, done);
        },
        [=](const RebasePlan &plan) mutable {
            if (plan.isUpToDate) {
                window->showSuccess(i18n("“%1” is already on top of %2, so there is nothing to rebase.", rebase.head.branch, rebase.ontoName));
                return;
            }
            rebase.plan = plan;
            loadUncommitted(window, rebase);
        });
}

bool canRebase(const MainWindow *window)
{
    const std::optional<Commit> onto = window->revisionGrid()->selectedCommit();
    return window->repository() && window->repository()->hasWorkTree() && !window->head().isDetached() && !window->head().commit.isEmpty() && onto
        && onto->id != window->head().commit && window->operationNotice()->operation().kind == Operation::Kind::None;
}
}

void addRebase(MainWindow *window)
{
    const auto run = [window] {
        const Commit onto = *window->revisionGrid()->selectedCommit();
        loadPlan(window, {.head = window->head(), .onto = onto, .ontoName = nameOf(window, onto)});
    };
    const auto isAvailable = [window] {
        return canRebase(window);
    };
    const QString icon = QStringLiteral("vcs-merge");
    window->commands()->add({
        .id = QStringLiteral("branch.rebase"),
        .text = i18nc("@action", "R&ebase Current Branch…"),
        .icon = icon,
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_E},
        .menu = MenuId::Commands,
        .section = 30,
        .changesRepository = true,
        .run = run,
        .isAvailable = isAvailable,
    });
    window->commands()->add({
        .id = QStringLiteral("commit.rebase"),
        .text = i18nc("@action", "R&ebase Current Branch onto This…"),
        .icon = icon,
        .shortcuts = {},
        .menu = MenuId::Commit,
        .section = 15,
        .changesRepository = true,
        .run = run,
        .isAvailable = isAvailable,
    });
}
