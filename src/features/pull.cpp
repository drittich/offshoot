#include "features/features.h"
#include "features/merge.h"

#include "app/commandregistry.h"
#include "views/refstree.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

namespace
{
void pull(MainWindow *window, const PullSource &source)
{
    const Head head = window->head();
    const QString name = source.remote + QLatin1Char('/') + source.branch;
    window->actions()->runNetworkWithResult<FetchedBranch>(
        i18n("Fetching “%1”", name),
        i18n("“%1” could not be fetched, so nothing was pulled.", name),
        [=](const Repository &repository, const auto &transfer, const auto &done) {
            repository.fetchForPull(source, head, transfer, done);
        },
        [=](const FetchedBranch &fetched) {
            merge(window, {.revision = fetched.revision, .text = name, .name = name}, MergeMode::FastForward, head.branch);
        });
}
}

void addPull(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    const auto hasRemotes = [window] {
        return !window->refsTree()->refs().remotes.isEmpty();
    };
    commands->add({
        .id = QStringLiteral("remote.quickPull"),
        .text = i18nc("@action", "Quick P&ull"),
        .icon = QStringLiteral("vcs-pull"),
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_P},
        .menu = MenuId::Commands,
        .section = 10,
        .changesRepository = true,
        .run =
            [window] {
                window->actions()->prepare<Remotes>(
                    i18n("The remotes could not be read."),
                    [](const Repository &repository, const auto &done) {
                        return repository.loadRemotes(done);
                    },
                    [window](const Remotes &remotes) {
                        if (const auto upstream = remotes.upstreamOf(window->head().branch)) {
                            pull(window, *upstream);
                        }
                    });
            },
        .isAvailable = hasRemotes,
    });
}
