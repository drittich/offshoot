#include "features/features.h"

#include "app/commandregistry.h"
#include "views/operationnotice.h"
#include "views/revisiongrid.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

namespace
{
/// Checks that there is something to commit and that the correction could reach its commit, then creates it.
void createCorrection(MainWindow *window, CorrectionKind kind)
{
    const Commit target = *window->revisionGrid()->selectedCommit();
    const QString failure =
        kind == CorrectionKind::Fixup ? i18n("The fixup commit could not be created.") : i18n("The squash commit could not be created.");
    const Head head = window->head();
    const auto create = [=] {
        window->actions()->run(failure, [=](const Repository &repository, const auto &done) {
            repository.commitCorrection(kind, target.id, head, done);
        });
    };
    const auto checkTarget = [=] {
        window->actions()->prepare<QList<Commit>>(
            failure,
            [=](const Repository &repository, const auto &done) {
                return repository.loadCommitsBetween(target.id, head.commit, done);
            },
            [=](const QList<Commit> &missing) {
                if (missing.isEmpty()) {
                    create();
                } else {
                    window->showError(i18n("“%1” is not part of the current branch, so a correction here could never be combined with it.", target.subject));
                }
            });
    };
    window->actions()->prepare<WorkingTreeStatus>(
        failure,
        [](const Repository &repository, const auto &done) {
            return repository.loadStatus(done);
        },
        [=](const WorkingTreeStatus &status) {
            if (status.staged.isEmpty()) {
                window->showError(i18n("Nothing is staged. First stage the changes that correct “%1” in the Commit window.", target.subject));
            } else {
                checkTarget();
            }
        });
}
}

void addCorrections(MainWindow *window)
{
    const auto add = [window](const QString &id, const QString &text, const QKeySequence &shortcut, CorrectionKind kind) {
        window->commands()->add({
            .id = id,
            .text = text,
            .icon = QStringLiteral("vcs-commit"),
            .shortcuts = {shortcut},
            .panel = window->revisionGrid(),
            .menu = MenuId::Commit,
            .section = 25,
            .changesRepository = true,
            .run = [window, kind] { createCorrection(window, kind); },
            .isAvailable =
                [window] {
                    return window->repository() && window->repository()->hasWorkTree() && !window->head().commit.isEmpty()
                        && window->revisionGrid()->selectedCommit() && window->operationNotice()->operation().kind == Operation::Kind::None;
                },
        });
    };
    add(QStringLiteral("commit.fixup"), i18nc("@action", "Create &Fixup Commit"), Qt::CTRL | Qt::Key_X, CorrectionKind::Fixup);
    add(QStringLiteral("commit.squash"), i18nc("@action", "Create S&quash Commit"), Qt::CTRL | Qt::SHIFT | Qt::Key_X, CorrectionKind::Squash);
}
