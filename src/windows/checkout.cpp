#include "windows/checkout.h"

#include "repository/pathtext.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/checkoutdialogs.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

namespace
{
struct Checkout {
    CheckoutTarget target;
    QString name;
    QString failure;
};

void keep(MainWindow *window, const Checkout &checkout, bool hasChanges)
{
    // Whatever went wrong, keeping them means that Git didn't touch them.
    const QString failure = hasChanges ? checkout.failure + QLatin1Char(' ') + i18n("Your uncommitted changes are untouched.") : checkout.failure;
    window->actions()->run(failure, [target = checkout.target](const Repository &repository, const auto &done) {
        repository.checkOut(target, done);
    });
}

void stash(MainWindow *window, const Checkout &checkout)
{
    const QString message = i18nc("message of a stash", "Before checking out %1", checkout.name);
    window->actions()->run(checkout.failure, [target = checkout.target, message](const Repository &repository, const auto &done) {
        repository.stashAndCheckOut(target, message, done);
    });
}

void discard(MainWindow *window, const Checkout &checkout, const ConfirmedFiles &changes)
{
    QStringList files;
    for (const ChangedFile &file : changes.files) {
        files << pathText(file.path);
    }
    confirmAction(window,
                  {
                      .question = i18n("Discard your changes and check out “%1”?", checkout.name),
                      .consequences = i18np("The uncommitted changes to %1 file will be lost for good:",
                                            "The uncommitted changes to %1 files will be lost for good:",
                                            files.size()),
                      .items = files,
                      .button = i18nc("@action:button", "Discard Changes"),
                      .icon = QStringLiteral("edit-delete"),
                  },
                  [=] {
                      window->actions()->run(checkout.failure, [=](const Repository &repository, const auto &done) {
                          repository.discardAndCheckOut(checkout.target, changes, done);
                      });
                  });
}

void askAboutChanges(MainWindow *window, const Checkout &checkout)
{
    if (!checkout.target.newBranch.isEmpty() && checkout.target.commit == window->head().commit) {
        keep(window, checkout, false);
        return;
    }
    window->actions()->prepare<WorkingTreeStatus>(
        checkout.failure,
        [](const Repository &repository, const auto &done) {
            return repository.loadStatus(done);
        },
        [=](const WorkingTreeStatus &status) {
            // Untracked files stay where they are, and Git won't overwrite them, so there is nothing to decide.
            const QList<ChangedFile> files = status.tracked();
            if (files.isEmpty()) {
                keep(window, checkout, false);
                return;
            }
            const ConfirmedFiles changes{.files = files, .stamps = window->repository()->stampFiles(files)};
            auto *dialog = new LocalChangesDialog(checkout.name, files.size(), window);
            QObject::connect(dialog, &QDialog::accepted, window, [=] {
                switch (dialog->choice()) {
                case LocalChangesDialog::Choice::Keep:
                    keep(window, checkout, true);
                    break;
                case LocalChangesDialog::Choice::Stash:
                    stash(window, checkout);
                    break;
                case LocalChangesDialog::Choice::Discard:
                    discard(window, checkout, changes);
                    break;
                }
            });
            openActionDialog(window, dialog);
        });
}

/// Without a branch, new commits belong to nothing once HEAD moves away.
void askAboutCommits(MainWindow *window, const Checkout &checkout)
{
    const Head head = window->head();
    if (!head.isDetached() || head.commit == checkout.target.commit) {
        askAboutChanges(window, checkout);
        return;
    }
    window->actions()->prepare<QList<Commit>>(
        checkout.failure,
        [=](const Repository &repository, const auto &done) {
            return repository.loadCommitsOnlyOn(Ref{.fullName = head.commit.toLatin1()}, Head{.branch = {}, .commit = checkout.target.commit, .shortCommit = {}}, done);
        },
        [=](const QList<Commit> &lost) {
            if (lost.isEmpty()) {
                askAboutChanges(window, checkout);
                return;
            }
            QStringList items;
            for (const Commit &commit : lost) {
                items << i18nc("@item short commit hash, subject", "%1 %2", commit.shortId, commit.subject);
            }
            confirmAction(window,
                          {
                              .question = i18n("Leave commits behind and check out “%1”?", checkout.name),
                              .consequences = i18np("%1 commit is on no branch or tag, and will be lost. To keep it, cancel and create a branch on it first:",
                                                    "%1 commits are on no branch or tag, and will be lost. To keep them, cancel and create a branch on them first:",
                                                    lost.size()),
                              .items = items,
                              .button = i18nc("@action:button", "Leave Behind"),
                              .icon = {},
                          },
                          [=] {
                              askAboutChanges(window, checkout);
                          });
        });
}
}

void checkOut(MainWindow *window, const CheckoutTarget &target, const QString &name, const QString &failure)
{
    askAboutCommits(window, {.target = target, .name = name, .failure = failure});
}
