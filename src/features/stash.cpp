#include "features/features.h"

#include "app/commandregistry.h"
#include "repository/pathtext.h"
#include "views/refstree.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"
#include "windows/stashdialog.h"

#include <KLocalizedString>

#include <algorithm>

namespace
{
bool hasWorkTree(const MainWindow *window)
{
    return window->repository() && window->repository()->hasWorkTree();
}

/// The stash selected in the left panel.
std::optional<Ref> selectedStash(const MainWindow *window)
{
    const std::optional<Ref> ref = window->refsTree()->selectedRef();
    return ref && ref->kind == Ref::Kind::Stash ? ref : std::nullopt;
}

/// The latest stash that the left panel shows.
std::optional<Ref> latestStash(const MainWindow *window)
{
    const QList<Ref> &refs = window->refsTree()->refs().all;
    const auto latest = std::ranges::find(refs, Ref::Kind::Stash, &Ref::kind);
    return latest == refs.end() ? std::nullopt : std::optional(*latest);
}

void stashChanges(MainWindow *window)
{
    const QString failure = i18n("The changes could not be stashed.");
    window->actions()->prepare<WorkingTreeStatus>(
        failure,
        [](const Repository &repository, const auto &done) {
            return repository.loadStatus(done);
        },
        [=](const WorkingTreeStatus &status) {
            auto *dialog = new StashDialog(status, window);
            QObject::connect(dialog, &QDialog::accepted, window, [=] {
                window->actions()->run(failure, [message = dialog->message(), untracked = dialog->includeUntracked()](const Repository &repository, const auto &done) {
                    repository.stash(message, untracked, done);
                });
            });
            openActionDialog(window, dialog);
        });
}

void apply(MainWindow *window, const Ref &stash)
{
    window->actions()->run(i18n("The stash “%1” could not be applied.", stash.message), [stash](const Repository &repository, const auto &done) {
        repository.applyStash(stash, done);
    });
}

void pop(MainWindow *window, const Ref &stash, bool onlyIfLatest)
{
    window->actions()->run(i18n("The stash “%1” could not be popped.", stash.message), [stash, onlyIfLatest](const Repository &repository, const auto &done) {
        repository.popStash(stash, onlyIfLatest, done);
    });
}

void drop(MainWindow *window, const Ref &stash)
{
    const QString failure = i18n("The stash “%1” could not be dropped.", stash.message);
    window->actions()->prepare<QList<QByteArray>>(
        failure,
        [stash](const Repository &repository, const auto &done) {
            return repository.loadStashFiles(stash, done);
        },
        [=](const QList<QByteArray> &paths) {
            QStringList files;
            for (const QByteArray &path : paths) {
                files << pathText(path);
            }
            confirmAction(window,
                          {
                              .question = i18n("Drop the stash “%1”?", stash.message),
                              .consequences = i18np("Its changes to %1 file will be lost:", "Its changes to %1 files will be lost:", files.size()),
                              .items = files,
                              .button = i18nc("@action:button", "Drop"),
                              .icon = QStringLiteral("edit-delete"),
                          },
                          [=] {
                              window->actions()->run(failure, [stash](const Repository &repository, const auto &done) {
                                  repository.dropStash(stash, done);
                              });
                          });
        });
}
}

void addStash(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    commands->add({
        .id = QStringLiteral("stash.create"),
        .text = i18nc("@action", "Stash Chan&ges…"),
        .icon = QStringLiteral("vcs-stash"),
        .shortcuts = {Qt::CTRL | Qt::ALT | Qt::Key_Up},
        .menu = MenuId::Commands,
        .section = 50,
        .changesRepository = true,
        .run = [window] { stashChanges(window); },
        // A stash is based on a commit.
        .isAvailable = [window] { return hasWorkTree(window) && !window->head().commit.isEmpty(); },
    });
    commands->add({
        .id = QStringLiteral("stash.popLatest"),
        .text = i18nc("@action", "Pop Lat&est Stash"),
        .icon = QStringLiteral("vcs-stash-pop"),
        .shortcuts = {Qt::CTRL | Qt::ALT | Qt::Key_Down},
        .menu = MenuId::Commands,
        .section = 50,
        .changesRepository = true,
        .run = [window] { pop(window, *latestStash(window), true); },
        .isAvailable = [window] { return hasWorkTree(window) && latestStash(window); },
    });

    const auto addToRefMenu = [=](const QString &id, const QString &text, const QString &icon, const std::function<void(const Ref &)> &run) {
        commands->add({
            .id = id,
            .text = text,
            .icon = icon,
            .shortcuts = {},
            .menu = MenuId::Ref,
            .section = 40,
            .changesRepository = true,
            .run = [=] { run(*selectedStash(window)); },
            .isAvailable = [window] { return hasWorkTree(window) && selectedStash(window); },
        });
    };
    addToRefMenu(QStringLiteral("stash.apply"), i18nc("@action", "&Apply Stash"), QStringLiteral("vcs-stash-pop"), [window](const Ref &stash) {
        apply(window, stash);
    });
    addToRefMenu(QStringLiteral("stash.pop"), i18nc("@action", "&Pop Stash"), QStringLiteral("vcs-stash-pop"), [window](const Ref &stash) {
        pop(window, stash, false);
    });
    addToRefMenu(QStringLiteral("stash.drop"), i18nc("@action", "Drop &Stash…"), QStringLiteral("edit-delete"), [window](const Ref &stash) {
        drop(window, stash);
    });
}
