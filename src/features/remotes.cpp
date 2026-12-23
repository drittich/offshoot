#include "features/features.h"

#include "app/commandregistry.h"
#include "views/refstree.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"
#include "windows/remotedialogs.h"

#include <KLocalizedString>

namespace
{
void fetch(MainWindow *window, const FetchOptions &options)
{
    const bool all = options.remote.isEmpty();
    window->actions()->runNetwork(all ? i18n("Fetching from all remotes") : i18n("Fetching from “%1”", options.remote),
                                  all ? i18n("Not all remotes could be fetched.") : i18n("“%1” could not be fetched.", options.remote),
                                  [options](const Repository &repository, const auto &transfer, const auto &done) {
                                      repository.fetch(options, transfer, done);
                                  });
}

void openFetchDialog(MainWindow *window, const Remotes &remotes)
{
    auto *dialog = new FetchDialog(remotes, remotes.defaultFor(window->head().branch), window);
    QObject::connect(dialog, &QDialog::accepted, window, [window, dialog] {
        fetch(window, dialog->options());
    });
    openActionDialog(window, dialog);
}

/// Reads the remotes, which may have changed since the last refresh.
void withRemotes(MainWindow *window, const std::function<void(const Remotes &)> &then)
{
    window->actions()->prepare<Remotes>(
        i18n("The remotes could not be read."),
        [](const Repository &repository, const auto &done) {
            return repository.loadRemotes(done);
        },
        then);
}
}

void addRemoteCommands(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    const auto hasRemotes = [window] {
        return !window->refsTree()->refs().remotes.isEmpty();
    };
    commands->add({
        .id = QStringLiteral("remote.quickFetch"),
        .text = i18nc("@action", "&Quick Fetch"),
        .icon = QStringLiteral("vcs-pull"),
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_Down},
        .menu = MenuId::Commands,
        .section = 10,
        .inToolBar = true,
        .changesRepository = true,
        .run =
            [window] {
                withRemotes(window, [window](const Remotes &remotes) {
                    if (const Remote *remote = remotes.defaultFor(window->head().branch)) {
                        fetch(window, {.remote = remote->name});
                    } else {
                        openFetchDialog(window, remotes);
                    }
                });
            },
        .isAvailable = hasRemotes,
    });
    commands->add({
        .id = QStringLiteral("remote.fetch"),
        .text = i18nc("@action", "&Fetch…"),
        .icon = QStringLiteral("vcs-pull"),
        .shortcuts = {},
        .menu = MenuId::Commands,
        .section = 10,
        .changesRepository = true,
        .run =
            [window] {
                withRemotes(window, [window](const Remotes &remotes) {
                    openFetchDialog(window, remotes);
                });
            },
        .isAvailable = hasRemotes,
    });
    commands->add({
        .id = QStringLiteral("remote.manage"),
        .text = i18nc("@action", "&Manage Remotes…"),
        .icon = QStringLiteral("folder-remote"),
        .shortcuts = {},
        .menu = MenuId::Repository,
        .section = 10,
        .changesRepository = true,
        .run = [window] { openActionDialog(window, new RemotesDialog(window)); },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
}
