#include "features/features.h"
#include "features/shownstash.h"

#include "app/commandregistry.h"
#include "views/diffpanel.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"
#include "windows/viewercommands.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QIcon>
#include <QSplitter>
#include <QTabWidget>

namespace
{
/// Compares the working directory with the index, or the index with HEAD.
void showUncommitted(MainWindow *window, DiffPanel *panel, const Revision &revision)
{
    QString title = i18nc("@title:group", "Diff with: Commit index");
    Revision from = Revision::Kind::Index;
    if (revision.kind == Revision::Kind::Index) {
        const QString &head = window->head().commit;
        const std::optional<Commit> commit = window->revisionGrid()->findCommit(head);
        title = head.isEmpty() ? i18nc("@title:group", "Diff with: empty tree")
            : commit           ? i18nc("@title:group commit id, subject", "Diff with: %1 %2", commit->shortId, commit->subject)
                               : i18nc("@title:group commit id", "Diff with: %1", head.first(7));
        from = head;
    }
    panel->showComparisons(window->repository(), {{title, {.from = from, .to = revision}}});
}

/// Shows what a stash holds: the changes to tracked files, then the untracked files.
void showStash(MainWindow *window, DiffPanel *panel, const Ref &stash)
{
    QList<DiffPanel::Group> groups{{i18nc("@title:group message of a stash", "Stash: %1", stash.message), {.from = stash.base, .to = stash.commit}}};
    if (!stash.untracked.isEmpty()) {
        groups.append({i18nc("@title:group", "Untracked files"), {.from = {}, .to = stash.untracked}});
    }
    panel->showComparisons(window->repository(), groups);
}

/// Compares the selected commit with each of its parents.
void showSelectedCommit(MainWindow *window, DiffPanel *panel)
{
    const RevisionGrid *grid = window->revisionGrid();
    if (const std::optional<Revision> revision = grid->selectedRevision(); revision && revision->isUncommitted()) {
        showUncommitted(window, panel, *revision);
        return;
    }
    const std::optional<Commit> commit = grid->selectedCommit();
    if (!commit) {
        panel->clear();
        return;
    }
    QList<DiffPanel::Group> groups;
    for (const QString &id : commit->parents) {
        const std::optional<Commit> parent = grid->findCommit(id);
        const QString title = parent ? i18nc("@title:group commit id, subject", "Diff with: %1 %2", parent->shortId, parent->subject)
                                     : i18nc("@title:group commit id", "Diff with: %1", id.first(commit->shortId.size()));
        groups.append({title, {.from = id, .to = commit->id}});
    }
    if (groups.isEmpty()) {
        groups.append({i18nc("@title:group", "Diff with: empty tree"), {.from = {}, .to = commit->id}});
    }
    panel->showComparisons(window->repository(), groups);
}

void rememberSplitter(QSplitter *splitter)
{
    const char key[] = "DiffSplitter";
    KConfigGroup settings = KSharedConfig::openConfig()->group(QStringLiteral("Layout"));
    splitter->setSizes({250, 600});
    splitter->restoreState(settings.readEntry(key, QByteArray()));
    QObject::connect(splitter, &QSplitter::splitterMoved, splitter, [splitter, settings, key]() mutable {
        settings.writeEntry(key, splitter->saveState());
    });
}
}

void addDiff(MainWindow *window)
{
    auto *panel = new DiffPanel;
    panel->setObjectName(QStringLiteral("diffPanel"));
    panel->splitter()->setObjectName(QStringLiteral("diffSplitter"));
    rememberSplitter(panel->splitter());
    window->viewerCommands()->addViewer(panel->viewer());
    window->detailTabs()->addTab(panel, QIcon::fromTheme(QStringLiteral("vcs-diff")), i18nc("@title:tab", "Diff"));

    auto *shownStash = new ShownStash(window);
    const auto showSelection = [=] {
        if (const std::optional<Ref> stash = shownStash->stash()) {
            showStash(window, panel, *stash);
        } else {
            showSelectedCommit(window, panel);
        }
    };
    QObject::connect(window->revisionGrid(), &RevisionGrid::selectedCommitChanged, panel, showSelection);
    QObject::connect(shownStash, &ShownStash::changed, panel, showSelection);
    QObject::connect(shownStash, &ShownStash::chosen, panel, [window, panel] {
        // The focus stays in the left panel.
        window->detailTabs()->setCurrentWidget(panel);
    });
    // The old repository's changes must not stay while the new one is being read.
    QObject::connect(window, &MainWindow::repositoryChanged, panel, &DiffPanel::clear);
    QObject::connect(panel, &DiffPanel::loadFailed, window, [window](const GitError &error) {
        window->showError(i18n("The changes could not be read."), error);
    });

    window->commands()->add({
        .id = QStringLiteral("navigate.diffTab"),
        .text = i18nc("@action", "Go to Di&ff"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_3},
        .menu = MenuId::Navigate,
        .section = 0,
        .run = [window, panel] { window->showDetailTab(panel); },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
}
