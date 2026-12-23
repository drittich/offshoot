#include "features/features.h"

#include "app/commandregistry.h"
#include "features/rebase.h"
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
void continueOperation(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    if (operation.kind == Operation::Kind::Rebase) {
        continueRebase(window);
        return;
    }
    window->actions()->run(
        i18n("The merge could not be completed."),
        [=](const Repository &repository, const auto &done) {
            repository.continueOperation(operation, done);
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
    return {
        .question = i18n("Abort the merge?"),
        .consequences = i18n("Everything staged since the merge began will be lost."),
        .button = i18nc("@action:button", "Abort Merge"),
        .failure = i18n("The merge could not be aborted."),
    };
}

void abortOperation(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    const AbortTexts texts = abortTexts(operation);
    const QString failure = texts.failure;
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
            QString consequences = texts.consequences;
            if (!files.isEmpty()) {
                consequences += QLatin1Char(' ') + i18n("So will all your changes to the files that were in conflict:");
            }
            confirmAction(window,
                          {
                              .question = texts.question,
                              .consequences = consequences,
                              .items = files,
                              .button = texts.button,
                              .icon = QStringLiteral("edit-undo"),
                          },
                          [=] {
                              window->actions()->run(failure, [=](const Repository &repository, const auto &done) {
                                  repository.abortOperation(operation, done);
                              });
                          });
        });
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
        .icon = QStringLiteral("go-next-skip"),
        .shortcuts = {},
        .menu = MenuId::Commands,
        .section = 40,
        .changesRepository = true,
        .run = [window] { skipRebasedCommit(window); },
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
