#include "features/rebase.h"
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

#include <QApplication>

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

QString describe(const Commit &commit)
{
    return i18nc("@item short commit hash, subject", "%1 %2", commit.shortId, commit.subject);
}

/// Says what a rebase did, if it is complete. Otherwise the notice about the unfinished operation explains it.
/// @p result is what to say if every commit made it.
void report(MainWindow *window, const QString &result, const RebaseOutcome &outcome)
{
    if (!outcome.isFinished) {
        return;
    }
    QStringList lines{result};
    if (!outcome.leftOut.isEmpty()) {
        lines[0] += QLatin1Char(' ')
            + i18np("%1 commit isn’t in it any more, because it was skipped or nothing was left of its changes:",
                    "%1 commits aren’t in it any more, because they were skipped or nothing was left of their changes:",
                    outcome.leftOut.size());
        constexpr qsizetype maximumLines = 5;
        for (const Commit &commit : outcome.leftOut.first(qMin(maximumLines, outcome.leftOut.size()))) {
            lines << i18nc("@item in a list", "• %1", describe(commit));
        }
        if (const qsizetype more = outcome.leftOut.size() - maximumLines; more > 0) {
            lines << i18np("and %1 more", "and %1 more", more);
        }
    }
    window->showSuccess(lines.join(QLatin1Char('\n')));
}

QString successText(const QString &branch, const QString &onto)
{
    return branch.isEmpty() ? i18n("HEAD was rebased onto %1.", onto) : i18n("“%1” was rebased onto %2.", branch, onto);
}

/// Says the same for a rebase that was unfinished.
QString successText(const Operation &operation)
{
    return successText(operation.rebasedBranch,
                       operation.ontoName.isEmpty() ? operation.onto.first(qMin(7, operation.onto.size()))
                                                    : i18nc("name of a branch or tag", "“%1”", operation.ontoName));
}

/// What the user is about to rebase.
struct Rebase {
    Head head;
    Commit onto;
    /// How messages call it.
    QString ontoName;
    /// Whether to show the preview even if there is nothing unusual in it.
    bool alwaysPreview = true;
    /// The remote branch at @p onto, if commits were removed from it that the current branch still has.
    QString rewrittenBranch = {};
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
            report(window, successText(rebase.head.branch, rebase.ontoName), outcome);
        });
}

void showPreview(MainWindow *window, const Rebase &rebase)
{
    auto *dialog = new RebaseDialog(rebase.head.branch, rebase.onto, rebase.plan, rebase.rewrittenBranch, window);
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
            const bool isUnusual = !rebase.plan.uncommitted.isEmpty() || rebase.plan.mergeCount > 0 || !rebase.rewrittenBranch.isEmpty();
            if (rebase.alwaysPreview || isUnusual) {
                showPreview(window, rebase);
            } else {
                start(window, rebase);
            }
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

void rebaseOntoFetched(MainWindow *window, const Head &head, const FetchedBranch &fetched, const QString &name)
{
    loadPlan(window,
             {
                 .head = head,
                 .onto = fetched.commit,
                 .ontoName = i18nc("name of a branch or tag", "“%1”", name),
                 .alwaysPreview = false,
                 .rewrittenBranch = fetched.wasRewritten ? name : QString(),
             });
}

void continueRebase(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    window->actions()->runWithResult<RebaseOutcome>(
        i18n("The rebase could not be continued."),
        [](const Repository &repository, const auto &done) {
            repository.continueRebase(done);
        },
        [=](const RebaseOutcome &outcome) {
            report(window, successText(operation), outcome);
        },
        QApplication::activeWindow()); // The window for resolving conflicts has this command too.
}

void skipRebasedCommit(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    confirmAction(window,
                  {
                      .question = i18nc("short commit hash, subject", "Skip the commit %1 “%2”?", operation.shortCommit, operation.subject),
                      .consequences = i18n("The rebased branch won’t have its changes. All uncommitted changes to tracked files, including the conflicts "
                                           "you have resolved for this commit, will be lost."),
                      .button = i18nc("@action:button", "Skip Commit"),
                      .icon = QStringLiteral("go-next-skip"),
                  },
                  [=] {
                      window->actions()->runWithResult<RebaseOutcome>(
                          i18n("The commit could not be skipped."),
                          [=](const Repository &repository, const auto &done) {
                              repository.skipRebasedCommit(operation, done);
                          },
                          [=](const RebaseOutcome &outcome) {
                              report(window, successText(operation), outcome);
                          });
                  });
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
        .text = i18nc("@action", "&Rebase Current Branch…"),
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
