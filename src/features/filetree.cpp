#include "features/features.h"

#include "app/commandregistry.h"
#include "views/diffpanel.h"
#include "views/filetree.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"
#include "windows/viewercommands.h"
#include "windows/windowsizes.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QIcon>
#include <QMenu>
#include <QSplitter>
#include <QTabWidget>

namespace
{
void showSelectedCommit(MainWindow *window, FileTree *tree)
{
    const RevisionGrid *grid = window->revisionGrid();
    if (const std::optional<Commit> commit = grid->selectedCommit()) {
        tree->showCommit(window->repository(), commit->id);
    } else {
        tree->showMessage(grid->selectedRevision() ? i18n("Select a commit to browse its files.") : QString());
    }
}

void rememberSplitter(QSplitter *splitter)
{
    const char key[] = "FileTreeSplitter";
    KConfigGroup settings = KSharedConfig::openConfig()->group(QStringLiteral("Layout"));
    splitter->setSizes({textWidth(splitter, 31), textWidth(splitter, 75)});
    splitter->restoreState(settings.readEntry(key, QByteArray()));
    QObject::connect(splitter, &QSplitter::splitterMoved, splitter, [splitter, settings, key]() mutable {
        settings.writeEntry(key, splitter->saveState());
    });
}
}

void addFileTree(MainWindow *window)
{
    FileTree *tree = window->fileTree();
    tree->setObjectName(QStringLiteral("fileTreePanel"));
    rememberSplitter(tree->splitter());
    window->viewerCommands()->addViewer(tree->viewer());
    window->detailTabs()->addTab(tree, QIcon::fromTheme(QStringLiteral("view-list-tree")), i18nc("@title:tab", "File tree"));

    QObject::connect(window->revisionGrid(), &RevisionGrid::selectedCommitChanged, tree, [window, tree] {
        showSelectedCommit(window, tree);
    });
    QObject::connect(window, &MainWindow::repositoryChanged, tree, &FileTree::clear);
    QObject::connect(tree, &FileTree::selectedFileChanged, window->commands(), &CommandRegistry::updateAvailability);
    // A command for the files of both this tab and the Diff tab depends on which one is shown.
    QObject::connect(window->detailTabs(), &QTabWidget::currentChanged, window->commands(), &CommandRegistry::updateAvailability);
    QObject::connect(tree, &FileTree::loadFailed, window, [window](const GitError &error) {
        window->showError(i18n("The files of the commit could not be read."), error);
    });

    window->commands()->add({
        .id = QStringLiteral("navigate.fileTreeTab"),
        .text = i18nc("@action", "Go to File &Tree"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_4},
        .menu = MenuId::Navigate,
        .section = 0,
        .run = [window, tree] { window->showDetailTab(tree); },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
    window->commands()->add({
        .id = QStringLiteral("navigate.findFile"),
        .text = i18nc("@action", "F&ind File…"),
        .icon = QStringLiteral("edit-find"),
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_F},
        .menu = MenuId::Navigate,
        .section = 5,
        .run =
            [window, tree] {
                window->showDetailTab(tree);
                tree->startSearch();
            },
        .isAvailable = [window] { return window->revisionGrid()->selectedCommit().has_value(); },
    });
    window->commands()->addToMenu(QStringLiteral("navigate.findFile"), MenuId::TreeFile, 100);
    QObject::connect(tree, &FileTree::contextMenuRequested, window, [window](const QPoint &position) {
        window->commands()->menu(MenuId::TreeFile)->popup(position);
    });

    FileList *changedFiles = window->diffPanel()->fileList();
    window->commands()->add({
        .id = QStringLiteral("file.showInTree"),
        .text = i18nc("@action", "Show in File &Tree"),
        .icon = QStringLiteral("view-list-tree"),
        .shortcuts = {Qt::Key_T},
        .panel = changedFiles,
        .menu = MenuId::ChangedFile,
        .section = 50,
        .run =
            [window, tree, changedFiles] {
                const QByteArray path = changedFiles->selectedFile()->file.path;
                window->showDetailTab(tree);
                tree->revealFile(path);
            },
        // Uncommitted work has no tree.
        .isAvailable = [window, changedFiles] { return changedFiles->selectedFile() && window->revisionGrid()->selectedCommit(); },
    });
    QObject::connect(changedFiles, &FileList::selectedFileChanged, window->commands(), &CommandRegistry::updateAvailability);
    QObject::connect(changedFiles, &FileList::contextMenuRequested, window, [window](const QPoint &position) {
        window->commands()->menu(MenuId::ChangedFile)->popup(position);
    });
}
