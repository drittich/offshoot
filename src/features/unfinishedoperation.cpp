#include "features/features.h"

#include "app/commandregistry.h"
#include "views/operationnotice.h"
#include "views/pathtext.h"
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
/// The texts that name the operation.
struct Texts {
    QString continueFailure;
    QString skipFailure;
    QString abortFailure;
    QString abortQuestion;
    QString abortButton;
    QString loss;
};

Texts textsFor(Operation::Kind kind)
{
    switch (kind) {
    case Operation::Kind::CherryPick:
        return {
            .continueFailure = i18n("The cherry-pick could not be completed."),
            .skipFailure = i18n("The commit could not be skipped."),
            .abortFailure = i18n("The cherry-pick could not be aborted."),
            .abortQuestion = i18n("Abort the cherry-pick?"),
            .abortButton = i18nc("@action:button", "Abort Cherry-Pick"),
            .loss = i18n("Everything staged since the cherry-pick began will be lost."),
        };
    case Operation::Kind::Revert:
        return {
            .continueFailure = i18n("The revert could not be completed."),
            .skipFailure = i18n("The commit could not be skipped."),
            .abortFailure = i18n("The revert could not be aborted."),
            .abortQuestion = i18n("Abort the revert?"),
            .abortButton = i18nc("@action:button", "Abort Revert"),
            .loss = i18n("Everything staged since the revert began will be lost."),
        };
    default:
        return {
            .continueFailure = i18n("The merge could not be completed."),
            .skipFailure = {},
            .abortFailure = i18n("The merge could not be aborted."),
            .abortQuestion = i18n("Abort the merge?"),
            .abortButton = i18nc("@action:button", "Abort Merge"),
            .loss = i18n("Everything staged since the merge began will be lost."),
        };
    }
}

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

void continueOperation(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    window->actions()->runWithResult<ApplyResult>(
        textsFor(operation.kind).continueFailure,
        [=](const Repository &repository, const auto &done) {
            repository.continueOperation(operation, done);
        },
        [=](const ApplyResult &result) { reportResult(window, operation, result); },
        QApplication::activeWindow()); // The window for resolving conflicts has this command too.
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
    const QString failure = textsFor(operation.kind).skipFailure;
    const QString question = operation.kind == Operation::Kind::Revert ? i18n("Skip the revert of “%1”?", operation.subject)
                                                                       : i18n("Skip the cherry-pick of “%1”?", operation.subject);
    confirmLeaving(window,
                   operation,
                   failure,
                   {
                       .question = question,
                       .consequences = i18n("Everything staged for this commit will be lost."),
                       .button = i18nc("@action:button", "Skip Commit"),
                       .icon = QStringLiteral("media-skip-forward"),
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
    const Texts texts = textsFor(operation.kind);
    const auto abort = [=] {
        window->actions()->run(texts.abortFailure, [=](const Repository &repository, const auto &done) {
            repository.abortOperation(operation, done);
        });
    };
    Confirmation confirmation{
        .question = texts.abortQuestion,
        .consequences = texts.loss,
        .button = texts.abortButton,
        .icon = QStringLiteral("edit-undo"),
    };
    if (operation.abortEffect == Operation::AbortEffect::KeepsEverything) {
        confirmation.consequences = i18n("The remaining commits will be left out. The commits already created and your uncommitted changes stay.");
        confirmAction(window, confirmation, abort);
        return;
    }
    if (operation.abortEffect == Operation::AbortEffect::RemovesCommits) {
        confirmation.consequences += QLatin1Char(' ') + i18n("Any commits already created from this series will be removed.");
    }
    confirmLeaving(window, operation, texts.abortFailure, confirmation, abort);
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
        .text = i18nc("@action", "&Resolve Conflicts…"),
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
        .text = i18nc("@action", "Continue &Operation"),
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
        .icon = QStringLiteral("media-skip-forward"),
        .shortcuts = {},
        .menu = MenuId::Commands,
        .section = 40,
        .changesRepository = true,
        .run = [window] { skipCommit(window); },
        .isAvailable = [notice] { return notice->operation().canBeSkipped(); },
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
            if (notice->operation().canBeSkipped()) {
                notice->addAction(skipAction);
            }
            notice->addAction(abortAction);
        }
        commands->updateAvailability();
    });
}
