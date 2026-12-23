#include "features/pull.h"
#include "features/features.h"
#include "features/merge.h"
#include "features/rebase.h"
#include "features/remotes.h"

#include "app/commandregistry.h"
#include "views/operationnotice.h"
#include "views/refstree.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"
#include "windows/pulldialog.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>

#include <optional>

namespace
{
KConfigGroup settings()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("Pull"));
}

constexpr char defaultActionKey[] = "DefaultAction";

/// What the user has chosen for F8. Nothing means a pull as Git is configured.
std::optional<PullAction> defaultAction()
{
    const QString stored = settings().readEntry(defaultActionKey, QString());
    if (stored == QLatin1String("merge")) {
        return PullAction::Merge;
    }
    if (stored == QLatin1String("rebase")) {
        return PullAction::Rebase;
    }
    return stored == QLatin1String("fetch") ? std::optional(PullAction::FetchOnly) : std::nullopt;
}

void setDefaultAction(PullAction action)
{
    const char *stored = action == PullAction::Merge ? "merge" : action == PullAction::Rebase ? "rebase" : "fetch";
    KConfigGroup group = settings();
    group.writeEntry(defaultActionKey, stored);
    group.syncNow();
}

PullAction configuredAction(const Remotes &remotes, const QString &branch)
{
    return remotes.rebasesOnPull(branch) ? PullAction::Rebase : PullAction::Merge;
}

/// Why nothing can be merged into the current branch or rebased now, or empty if it can.
QString pullProblem(const MainWindow *window)
{
    if (!window->repository()->hasWorkTree()) {
        return i18n("This repository has no working tree, so nothing can be merged or rebased. You can still fetch.");
    }
    if (window->operationNotice()->operation().kind != Operation::Kind::None) {
        return i18n("Something is unfinished in this working tree or files are in conflict. Finish or abort that before you pull. You can still fetch.");
    }
    if (window->head().isDetached()) {
        return i18n("HEAD is detached, so there is no branch to pull into. Check out a branch first. You can still fetch.");
    }
    if (window->head().commit.isEmpty()) {
        return i18n("The branch “%1” has no commits yet, so there is nothing to merge into or rebase. You can still fetch.", window->head().branch);
    }
    return {};
}

/// Fetches a branch, then merges it into the current branch or rebases that onto it.
void pull(MainWindow *window, const PullSource &source, PullAction action)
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
            if (!window->isVisible()) {
                return; // The user closed it during the fetch.
            }
            const Head now{.branch = head.branch, .commit = fetched.currentCommit, .shortCommit = {}};
            // Unlike a merge, a rebase needs a clean working tree even if the branch only has to move forward.
            if (action == PullAction::Rebase && !fetched.canFastForward) {
                rebaseOntoFetched(window, now, fetched, name);
            } else {
                merge(window, {.revision = fetched.revision, .text = name, .name = name}, MergeMode::FastForward, now);
            }
        });
}

void openPullDialog(MainWindow *window, const Remotes &remotes)
{
    const QString branch = window->head().branch;
    const PullDialog::Situation situation{
        .branch = branch,
        .problem = pullProblem(window),
        .action = defaultAction().value_or(configuredAction(remotes, branch)),
    };
    auto *dialog = new PullDialog(remotes, window->refsTree()->refs(), situation, window);
    QObject::connect(dialog, &QDialog::accepted, window, [=, upstream = remotes.upstreamOf(branch)] {
        const PullAction action = dialog->action();
        if (dialog->isNewDefault()) {
            setDefaultAction(action);
        }
        if (action == PullAction::FetchOnly) {
            fetch(window, {.remote = dialog->remote()});
        } else if (upstream && upstream->remote == dialog->remote() && upstream->branch == dialog->branch()) {
            pull(window, *upstream, action);
        } else {
            pull(window, {.remote = dialog->remote(), .branch = dialog->branch()}, action);
        }
    });
    openActionDialog(window, dialog);
}

/// Pulls from the upstream without asking, or opens the dialog, which explains why that isn't possible.
/// Without @p action, Git's configuration decides whether to merge or rebase.
void quickPull(MainWindow *window, std::optional<PullAction> action)
{
    withRemotes(window, [=](const Remotes &remotes) {
        const QString branch = window->head().branch;
        const std::optional<PullSource> upstream = remotes.upstreamOf(branch);
        if (upstream && pullProblem(window).isEmpty()) {
            pull(window, *upstream, action.value_or(configuredAction(remotes, branch)));
        } else {
            openPullDialog(window, remotes);
        }
    });
}
}

void pullBranch(MainWindow *window, const QString &remote, const QString &branch)
{
    withRemotes(window, [=](const Remotes &remotes) {
        if (!pullProblem(window).isEmpty()) {
            openPullDialog(window, remotes);
            return;
        }
        const QString current = window->head().branch;
        const std::optional<PullSource> upstream = remotes.upstreamOf(current);
        const bool isUpstream = upstream && upstream->remote == remote && upstream->branch == branch;
        pull(window, {.remote = remote, .branch = branch, .isUpstream = isUpstream}, configuredAction(remotes, current));
    });
}

void addPull(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    const QString icon = QStringLiteral("vcs-pull");
    const auto hasRemotes = [window] {
        return !window->refsTree()->refs().remotes.isEmpty();
    };
    commands->add({
        .id = QStringLiteral("remote.pull"),
        .text = i18nc("@action", "&Pull…"),
        .icon = icon,
        .shortcuts = {Qt::CTRL | Qt::Key_Down},
        .menu = MenuId::Commands,
        .section = 10,
        .inToolBar = true,
        .changesRepository = true,
        .run =
            [window] {
                withRemotes(window, [window](const Remotes &remotes) {
                    openPullDialog(window, remotes);
                });
            },
        .isAvailable = hasRemotes,
    });
    commands->add({
        .id = QStringLiteral("remote.quickPull"),
        .text = i18nc("@action", "Quick Pu&ll"),
        .icon = icon,
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_P},
        .menu = MenuId::Commands,
        .section = 10,
        .changesRepository = true,
        .run = [window] { quickPull(window, {}); },
        .isAvailable = hasRemotes,
    });
    commands->add({
        .id = QStringLiteral("remote.defaultPull"),
        .text = i18nc("@action", "Qu&ick Pull or Fetch"),
        .icon = icon,
        .shortcuts = {Qt::Key_F8},
        .menu = MenuId::Commands,
        .section = 10,
        .changesRepository = true,
        .run =
            [window] {
                if (const std::optional<PullAction> action = defaultAction(); action == PullAction::FetchOnly) {
                    window->commands()->action(QStringLiteral("remote.quickFetch"))->trigger();
                } else {
                    quickPull(window, action);
                }
            },
        .isAvailable = hasRemotes,
    });
}
