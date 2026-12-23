#include "features/features.h"

#include "app/commandregistry.h"
#include "features/rebase.h"
#include "repository/pathtext.h"
#include "views/operationnotice.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/conflictwindow.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QPointer>

#include <memory>

namespace
{
/// Says so if commits were left out. Everything else shows in the history or the notice.
void reportResult(MainWindow *window, const Operation &operation, const ApplyResult &result)
{
    if (result.emptyCommits == 0) {
        return;
    }
    if (operation.abortEffect == Operation::AbortEffect::RestoresState) {
        window->showSuccess(i18n("The result has no changes compared to the current commit, so no commit was created."));
    } else {
        window->showSuccess(i18np("One commit was left out, because it would have changed nothing here.",
                                  "%1 commits were left out, because they would have changed nothing here.",
                                  result.emptyCommits));
    }
}

QString continueFailure(Operation::Kind kind)
{
    switch (kind) {
    case Operation::Kind::CherryPick:
        return i18n("The cherry-pick could not be completed.");
    case Operation::Kind::Revert:
        return i18n("The revert could not be completed.");
    default:
        return i18n("The merge could not be completed.");
    }
}

void continueOperation(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    if (operation.kind == Operation::Kind::Rebase) {
        continueRebase(window);
        return;
    }
    window->actions()->runWithResult<ApplyResult>(
        continueFailure(operation.kind),
        [=](const Repository &repository, const auto &done) {
            repository.continueOperation(operation, done);
        },
        [=](const ApplyResult &result) {
            reportResult(window, operation, result);
        },
        QApplication::activeWindow()); // The window for resolving conflicts has this command too.
}

struct AbortTexts {
    QString question;
    QString consequences;
    QString button;
    QString failure;
};

AbortTexts abortTexts(const Operation &operation)
{
    if (operation.kind == Operation::Kind::Rebase) {
        return {
            .question = i18n("Abort the rebase?"),
            .consequences = (operation.rebasedBranch.isEmpty() ? i18n("HEAD goes back to where it was before.")
                                                               : i18n("“%1” goes back to where it was before.", operation.rebasedBranch))
                + QLatin1Char(' ') + i18n("Everything done since the rebase began will be lost, including all uncommitted changes to tracked files."),
            .button = i18nc("@action:button", "Abort Rebase"),
            .failure = i18n("The rebase could not be aborted."),
        };
    }
    if (operation.isApplying()) {
        const bool isRevert = operation.kind == Operation::Kind::Revert;
        QString consequences = isRevert ? i18n("Everything staged since the revert began will be lost.")
                                        : i18n("Everything staged since the cherry-pick began will be lost.");
        if (operation.abortEffect == Operation::AbortEffect::RemovesCommits) {
            consequences += QLatin1Char(' ') + i18n("Any commits already created from this series will be removed.");
        } else if (operation.abortEffect == Operation::AbortEffect::KeepsEverything) {
            consequences = i18n("The remaining commits will be left out. The commits already created and your uncommitted changes stay.");
        }
        return {
            .question = isRevert ? i18n("Abort the revert?") : i18n("Abort the cherry-pick?"),
            .consequences = consequences,
            .button = isRevert ? i18nc("@action:button", "Abort Revert") : i18nc("@action:button", "Abort Cherry-Pick"),
            .failure = isRevert ? i18n("The revert could not be aborted.") : i18n("The cherry-pick could not be aborted."),
        };
    }
    return {
        .question = i18n("Abort the merge?"),
        .consequences = i18n("Everything staged since the merge began will be lost."),
        .button = i18nc("@action:button", "Abort Merge"),
        .failure = i18n("The merge could not be aborted."),
    };
}

/// Asks before the files that are or were in conflict are reset. @p confirmation says the rest that will be lost.
void confirmLeaving(MainWindow *window,
                    const Operation &operation,
                    const QString &failure,
                    const Confirmation &confirmation,
                    const std::function<void()> &confirmed)
{
    window->actions()->prepare<QList<QByteArray>>(
        failure,
        [](const Repository &repository, const auto &done) {
            return repository.loadResolvedFiles(done);
        },
        [=](const QList<QByteArray> &resolved) {
            QStringList files;
            for (const Conflict &conflict : operation.conflicts) {
                files << pathText(conflict.path);
            }
            for (const QByteArray &path : resolved) {
                files << pathText(path);
            }
            files.removeDuplicates();
            Confirmation complete = confirmation;
            complete.items = files;
            if (!files.isEmpty()) {
                complete.consequences += QLatin1Char(' ') + i18n("So will all your changes to the files that were in conflict:");
            }
            confirmAction(window, complete, confirmed);
        });
}

void skipCommit(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    const QString failure = i18n("The commit could not be skipped.");
    const QString question = operation.kind == Operation::Kind::Revert ? i18n("Skip the revert of “%1”?", operation.subject)
                                                                       : i18n("Skip the cherry-pick of “%1”?", operation.subject);
    confirmLeaving(window,
                   operation,
                   failure,
                   {
                       .question = question,
                       .consequences = i18n("Everything staged for this commit will be lost."),
                       .button = i18nc("@action:button", "Skip Commit"),
                       .icon = QStringLiteral("go-next-skip"),
                   },
                   [=] {
                       window->actions()->runWithResult<ApplyResult>(
                           failure,
                           [=](const Repository &repository, const auto &done) {
                               repository.skipCommit(operation, done);
                           },
                           [=](const ApplyResult &result) { reportResult(window, operation, result); });
                   });
}

void abortOperation(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    const AbortTexts texts = abortTexts(operation);
    const Confirmation confirmation{
        .question = texts.question,
        .consequences = texts.consequences,
        .button = texts.button,
        .icon = QStringLiteral("edit-undo"),
    };
    const auto abort = [=] {
        window->actions()->run(texts.failure, [=](const Repository &repository, const auto &done) {
            repository.abortOperation(operation, done);
        });
    };
    if (operation.abortEffect == Operation::AbortEffect::KeepsEverything) {
        confirmAction(window, confirmation, abort);
    } else {
        confirmLeaving(window, operation, texts.failure, confirmation, abort);
    }
}
}

void addUnfinishedOperation(MainWindow *window)
{
    OperationNotice *notice = window->operationNotice();
    QObject::connect(window, &MainWindow::repositoryChanged, notice, &OperationNotice::clear);
    QObject::connect(window, &MainWindow::refreshed, notice, [=] {
        if (window->repository()->hasWorkTree()) {
            notice->load(window->repository(), window->head());
        }
    });
    QObject::connect(notice, &OperationNotice::loadFailed, window, [window](const GitError &error) {
        window->showError(i18n("Whether a merge or similar is unfinished could not be read."), error);
    });

    CommandRegistry *commands = window->commands();
    const auto conflictWindow = std::make_shared<QPointer<ConflictWindow>>();
    QAction *resolveAction = commands->add({
        .id = QStringLiteral("operation.resolve"),
        .text = i18nc("@action", "Resol&ve Conflicts…"),
        .icon = QStringLiteral("vcs-conflicting"),
        .shortcuts = {},
        .menu = MenuId::Commands,
        .section = 40,
        .run =
            [window, conflictWindow] {
                // A window that was closed is still there for a moment.
                if (!*conflictWindow || (*conflictWindow)->isHidden()) {
                    *conflictWindow = new ConflictWindow(window);
                }
                (*conflictWindow)->present();
            },
        .isAvailable = [notice] { return !notice->operation().conflicts.isEmpty(); },
    });
    QAction *continueAction = commands->add({
        .id = QStringLiteral("operation.continue"),
        .text = i18nc("@action", "Co&ntinue Operation"),
        .icon = QStringLiteral("dialog-ok-apply"),
        .shortcuts = {},
        .menu = MenuId::Commands,
        .section = 40,
        .changesRepository = true,
        .run = [window] { continueOperation(window); },
        .isAvailable = [notice] { return notice->operation().canBeFinished() && notice->operation().conflicts.isEmpty(); },
    });
    QAction *skipAction = commands->add({
        .id = QStringLiteral("operation.skip"),
        .text = i18nc("@action", "S&kip Commit…"),
        .icon = QStringLiteral("go-next-skip"),
        .shortcuts = {},
        .menu = MenuId::Commands,
        .section = 40,
        .changesRepository = true,
        .run =
            [window] {
                if (window->operationNotice()->operation().kind == Operation::Kind::Rebase) {
                    skipRebasedCommit(window);
                } else {
                    skipCommit(window);
                }
            },
        .isAvailable = [notice] { return notice->operation().canBeSkipped; },
    });
    QAction *abortAction = commands->add({
        .id = QStringLiteral("operation.abort"),
        .text = i18nc("@action", "&Abort Operation…"),
        .icon = QStringLiteral("dialog-cancel"),
        .shortcuts = {},
        .menu = MenuId::Commands,
        .section = 40,
        .changesRepository = true,
        .run = [window] { abortOperation(window); },
        .isAvailable = [notice] { return notice->operation().canBeFinished(); },
    });
    // The notice's buttons show these texts.
    resolveAction->setIconText(i18nc("@action:button", "Resolve Conflicts…"));
    continueAction->setIconText(i18nc("@action:button", "Continue"));
    skipAction->setIconText(i18nc("@action:button", "Skip…"));
    abortAction->setIconText(i18nc("@action:button", "Abort…"));

    QObject::connect(notice, &OperationNotice::operationChanged, window, [=] {
        notice->removeAction(resolveAction);
        notice->removeAction(continueAction);
        notice->removeAction(skipAction);
        notice->removeAction(abortAction);
        if (!notice->operation().conflicts.isEmpty()) {
            notice->addAction(resolveAction);
        }
        if (notice->operation().canBeFinished()) {
            notice->addAction(continueAction);
            if (notice->operation().canBeSkipped) {
                notice->addAction(skipAction);
            }
            notice->addAction(abortAction);
        }
        commands->updateAvailability();
    });
}
