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
void continueOperation(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    window->actions()->run(
        i18n("The merge could not be completed."),
        [=](const Repository &repository, const auto &done) {
            repository.continueOperation(operation, done);
        },
        QApplication::activeWindow()); // The window for resolving conflicts has this command too.
}

void abortOperation(MainWindow *window)
{
    const Operation operation = window->operationNotice()->operation();
    const QString failure = i18n("The merge could not be aborted.");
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
            QString consequences = i18n("Everything staged since the merge began will be lost.");
            if (!files.isEmpty()) {
                consequences += QLatin1Char(' ') + i18n("So will all your changes to the files that were in conflict:");
            }
            confirmAction(window,
                          {
                              .question = i18n("Abort the merge?"),
                              .consequences = consequences,
                              .items = files,
                              .button = i18nc("@action:button", "Abort Merge"),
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
    abortAction->setIconText(i18nc("@action:button", "Abort…"));

    QObject::connect(notice, &OperationNotice::operationChanged, window, [=] {
        notice->removeAction(resolveAction);
        notice->removeAction(continueAction);
        notice->removeAction(abortAction);
        if (!notice->operation().conflicts.isEmpty()) {
            notice->addAction(resolveAction);
        }
        if (notice->operation().canBeFinished()) {
            notice->addAction(continueAction);
            notice->addAction(abortAction);
        }
        commands->updateAvailability();
    });
}
