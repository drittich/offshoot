#include "features/features.h"
#include "features/shownstash.h"

#include "app/commandregistry.h"
#include "features/comparecommits.h"
#include "views/comparisonbar.h"
#include "views/diffpanel.h"
#include "views/filelist.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"
#include "windows/stagingcommands.h"
#include "windows/viewercommands.h"
#include "windows/windowsizes.h"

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

/// Compares what the user chose to compare, or else shows what the selected row changed.
void showSelection(MainWindow *window, DiffPanel *panel, ComparisonBar *bar, const CompareCommits *compare)
{
    const std::optional<CompareCommits::Sides> sides = compare->sides();
    bar->setVisible(sides.has_value());
    if (sides) {
        const auto &[base, target] = *sides;
        bar->setSides(base.name, target.name);
        panel->showComparisons(window->repository(), {{i18nc("@title:group", "Diff with: %1", base.name), {.from = base.revision, .to = target.revision}}});
    } else if (window->revisionGrid()->selectedRevisions().size() > 2) {
        panel->showMessage(i18n("Select one commit to see its changes, or two to compare them."));
    } else {
        showSelectedCommit(window, panel);
    }
}

void rememberSplitter(QSplitter *splitter)
{
    const char key[] = "DiffSplitter";
    KConfigGroup settings = KSharedConfig::openConfig()->group(QStringLiteral("Layout"));
    splitter->setSizes({textWidth(splitter, 31), textWidth(splitter, 75)});
    splitter->restoreState(settings.readEntry(key, QByteArray()));
    QObject::connect(splitter, &QSplitter::splitterMoved, splitter, [splitter, settings, key]() mutable {
        settings.writeEntry(key, splitter->saveState());
    });
}

/// Lets the user stage and unstage while the panel shows uncommitted work.
void addStaging(MainWindow *window, DiffPanel *panel)
{
    FileList *files = panel->fileList();
    auto *staging = new StagingCommands({
        .mainWindow = window,
        .window = window,
        .commands = window->commands(),
        .unstaged = files,
        .staged = files,
        .diff = panel,
    });
    const QStringList ids = StagingCommands::unstagedFileCommandIds() + StagingCommands::stagedFileCommandIds();
    for (const QString &id : ids) {
        window->commands()->addToMenu(id, MenuId::ChangedFile, 0);
    }
    // The file's diff is read again each time.
    QObject::connect(files, &FileList::selectedFileChanged, staging, [files, staging] {
        if (const QList<ChangedFile> selected = files->selectedFiles(); !selected.isEmpty()) {
            staging->noteShownFiles(selected);
        }
    });
}
}

void addDiff(MainWindow *window)
{
    DiffPanel *panel = window->diffPanel();
    panel->setObjectName(QStringLiteral("diffPanel"));
    panel->splitter()->setObjectName(QStringLiteral("diffSplitter"));
    rememberSplitter(panel->splitter());
    window->viewerCommands()->addViewer(panel->viewer());
    addStaging(window, panel);
    window->detailTabs()->addTab(panel, QIcon::fromTheme(QStringLiteral("vcs-diff")), i18nc("@title:tab", "Diff"));

    auto *shownStash = new ShownStash(window);
    auto *compare = new CompareCommits(window);
    auto *bar = new ComparisonBar(compare->swapAction(), compare->stopAction());
    bar->hide();
    panel->addBar(bar);
    const auto show = [=] {
        if (const std::optional<Ref> stash = shownStash->stash()) {
            bar->hide();
            showStash(window, panel, *stash);
        } else {
            showSelection(window, panel, bar, compare);
        }
    };
    QObject::connect(compare, &CompareCommits::changed, panel, show);
    QObject::connect(shownStash, &ShownStash::changed, panel, show);
    // Comparing ends showing a stash and the other way round.
    QObject::connect(compare, &CompareCommits::requested, shownStash, &ShownStash::clear);
    QObject::connect(shownStash, &ShownStash::chosen, compare, [window, panel, compare] {
        if (compare->sides()) {
            compare->stop();
        }
        // The focus stays in the left panel.
        window->detailTabs()->setCurrentWidget(panel);
    });
    QObject::connect(compare, &CompareCommits::requested, panel, [window, panel] {
        // The focus stays in the grid, where the next commit to compare is chosen.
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
