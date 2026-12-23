#include "windows/filehistorywindow.h"

#include "app/commandregistry.h"
#include "views/commitview.h"
#include "views/diffpanel.h"
#include "views/filecontents.h"
#include "views/fileviewer.h"
#include "views/pathtext.h"
#include "views/revisiongrid.h"
#include "views/textview.h"
#include "windows/filetools.h"
#include "windows/mainwindow.h"
#include "windows/viewercommands.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QSplitter>
#include <QTabWidget>

#include <utility>

FileHistoryWindow::FileHistoryWindow(MainWindow *mainWindow, const FileRevision &file)
    : SecondaryWindow(mainWindow)
    , m_file(file)
    , m_grid(new RevisionGrid)
    , m_tabs(new QTabWidget)
    , m_commitView(new CommitView)
    , m_diff(new DiffPanel)
    , m_viewer(new FileViewer)
    , m_contents(new FileContents(m_viewer))
    , m_splitter(new QSplitter(Qt::Vertical))
{
    setObjectName(QStringLiteral("fileHistoryWindow"));
    setContents(createContents());
    addCommands();
    viewerCommands()->addViewer(m_diff->viewer());
    viewerCommands()->addViewer(m_viewer);
    auto *tools = new FileTools(this,
                                {
                                    .commands = commands(),
                                    .panel = m_diff,
                                    .repository = [this] { return repository(); },
                                    .selected = [this] { return FileTools::Selection(m_diff); },
                                    .showError = [this](const QString &message, const GitError &error) { showError(message, error); },
                                });
    tools->addViewer(m_diff->viewer());
    connect(m_diff->fileList(), &FileList::selectedFileChanged, commands(), &CommandRegistry::updateAvailability);
    resize(1000, 700);
    setAutoSaveSettings(QStringLiteral("FileHistoryWindow"));

    connect(m_grid, &RevisionGrid::selectedCommitChanged, this, &FileHistoryWindow::showSelectedCommit);
    connect(m_tabs, &QTabWidget::currentChanged, this, &FileHistoryWindow::showFile);
    connect(m_commitView, &CommitView::commitActivated, this, [this](const QString &id) {
        if (m_grid->findCommit(id)) {
            m_grid->selectCommit(id);
        } else {
            // It didn't change the file, so only the main window has it.
            this->mainWindow()->revisionGrid()->selectCommit(id);
            this->mainWindow()->raise();
            this->mainWindow()->activateWindow();
        }
    });
    connect(m_commitView, &CommitView::contextMenuRequested, this, [this](const QPoint &position) {
        QMenu *menu = m_commitView->createStandardContextMenu();
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->popup(position);
    });
    connect(m_commitView, &CommitView::loadFailed, this, [this](const GitError &error) {
        showError(i18n("The commit's details could not be read."), error);
    });
    connect(m_diff, &DiffPanel::loadFailed, this, [this](const GitError &error) {
        showError(i18n("The changes could not be read."), error);
    });
    connect(m_contents, &FileContents::loadFailed, this, [this](const GitError &error) {
        m_viewedCommit.clear();
        showError(i18n("The file could not be read."), error);
    });
    connect(mainWindow, &MainWindow::refreshed, this, &FileHistoryWindow::reload);

    const QAction *relativeDates = mainWindow->commands()->action(QStringLiteral("view.relativeDates"));
    m_grid->setRelativeDates(relativeDates->isChecked());
    connect(relativeDates, &QAction::toggled, m_grid, &RevisionGrid::setRelativeDates);

    m_grid->showCommits({}, {}, i18n("Reading the history…"));
    updateTitle();
    reload();
    m_grid->setFocus();
}

FileHistoryWindow::~FileHistoryWindow()
{
    KSharedConfig::openConfig()->group(QStringLiteral("Layout")).writeEntry("FileHistorySplitter", m_splitter->saveState());
}

QWidget *FileHistoryWindow::createContents()
{
    m_viewer->setObjectName(QStringLiteral("fileView"));
    m_viewer->textView()->setAccessibleName(i18n("Contents of the file"));

    m_tabs->setObjectName(QStringLiteral("fileHistoryTabs"));
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(m_commitView, QIcon::fromTheme(QStringLiteral("vcs-commit")), i18nc("@title:tab", "Commit"));
    m_tabs->addTab(m_diff, QIcon::fromTheme(QStringLiteral("vcs-diff")), i18nc("@title:tab", "Diff"));
    m_tabs->addTab(m_viewer, QIcon::fromTheme(QStringLiteral("document-preview")), i18nc("@title:tab", "View"));
    m_tabs->setCurrentWidget(m_diff);

    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(m_grid);
    m_splitter->addWidget(m_tabs);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setSizes({250, 450});
    m_splitter->restoreState(KSharedConfig::openConfig()->group(QStringLiteral("Layout")).readEntry("FileHistorySplitter", QByteArray()));
    return m_splitter;
}

void FileHistoryWindow::addCommands()
{
    const auto add = [this](const QString &id, const QString &text, const QKeySequence &key, const std::function<void()> &run) {
        commands()->add({.id = id, .text = text, .icon = {}, .shortcuts = {key}, .run = run, .isAvailable = {}});
    };
    add(QStringLiteral("fileHistory.goToGrid"), i18nc("@action", "Go to Commits"), Qt::CTRL | Qt::Key_1, [this] {
        m_grid->setFocus(Qt::ShortcutFocusReason);
    });
    add(QStringLiteral("fileHistory.goToCommit"), i18nc("@action", "Go to Commit Details"), Qt::CTRL | Qt::Key_2, [this] {
        showTab(m_commitView);
    });
    add(QStringLiteral("fileHistory.goToDiff"), i18nc("@action", "Go to Diff"), Qt::CTRL | Qt::Key_3, [this] {
        showTab(m_diff);
    });
    add(QStringLiteral("fileHistory.goToView"), i18nc("@action", "Go to View"), Qt::CTRL | Qt::Key_4, [this] {
        showTab(m_viewer);
    });
    add(QStringLiteral("fileHistory.nextTab"), i18nc("@action", "Next Tab"), Qt::CTRL | Qt::Key_Tab, [this] {
        moveThroughTabs(1);
    });
    add(QStringLiteral("fileHistory.previousTab"), i18nc("@action", "Previous Tab"), Qt::CTRL | Qt::SHIFT | Qt::Key_Tab, [this] {
        moveThroughTabs(-1);
    });
    add(QStringLiteral("fileHistory.refresh"), i18nc("@action", "Refresh"), Qt::Key_F5, [this] {
        mainWindow()->refresh();
    });
}

void FileHistoryWindow::showTab(QWidget *tab)
{
    m_tabs->setCurrentWidget(tab);
    // The list of files is usually hidden.
    QWidget *target = tab == m_diff ? m_diff->viewer() : tab;
    target->setFocus(Qt::ShortcutFocusReason);
}

void FileHistoryWindow::moveThroughTabs(int step)
{
    const bool hadFocus = m_tabs->isAncestorOf(QApplication::focusWidget());
    m_tabs->setCurrentIndex((m_tabs->currentIndex() + step + m_tabs->count()) % m_tabs->count());
    if (hadFocus) {
        showTab(m_tabs->currentWidget());
    }
}

void FileHistoryWindow::reload()
{
    m_loadingRefs = repository()->loadRefs([this](const std::expected<Refs, GitError> &refs) {
        if (refs) { // The main window reads them too, and says so if that fails.
            m_grid->setRefs(*refs);
        }
    });
    m_loading = repository()->loadFileHistory(m_file, mainWindow()->head(), [this](const std::expected<FileHistory, GitError> &result) {
        if (!result) {
            if (m_history.commits.isEmpty()) {
                m_grid->showCommits({}, {}, {});
            }
            showError(i18n("The file's history could not be read."), result.error());
            return;
        }
        m_history = *result;
        m_grid->showCommits(m_history.commits, m_history.latestChange, i18n("No commits have changed this file."));
    });
}

QByteArray FileHistoryWindow::pathInSelectedCommit() const
{
    const std::optional<Commit> commit = m_grid->selectedCommit();
    return commit ? m_history.paths.value(commit->id) : QByteArray();
}

void FileHistoryWindow::updateTitle()
{
    const QString path = pathText(m_file.path);
    const QByteArray selected = pathInSelectedCommit();
    if (selected.isEmpty() || selected == m_file.path) {
        setCaption(i18nc("@title:window path", "File history: %1", path));
    } else {
        setCaption(i18nc("@title:window path, the file's other path in the selected commit", "File history: %1 (selected commit: %2)", path, pathText(selected)));
    }
}

void FileHistoryWindow::showSelectedCommit()
{
    updateTitle();
    if (const std::optional<Commit> commit = m_grid->selectedCommit()) {
        m_commitView->showCommit(repository(), *commit, m_grid->childrenOf(commit->id));
    } else {
        m_commitView->clearCommit();
    }
    showDiff();
    showFile();
}

void FileHistoryWindow::showDiff()
{
    const std::optional<Commit> commit = m_grid->selectedCommit();
    if (!commit) {
        m_diff->clear();
        return;
    }
    const QByteArray path = pathInSelectedCommit();
    QList<DiffPanel::Group> groups;
    for (const QString &id : commit->parents) {
        const QString title = i18nc("@title:group commit id", "Diff with: %1", id.first(commit->shortId.size()));
        groups.append({title, {.from = id, .to = commit->id}, path});
    }
    if (groups.isEmpty()) {
        groups.append({{}, {.from = {}, .to = commit->id}, path});
    }
    // Only a merge needs the list, to choose a parent.
    m_diff->fileList()->setVisible(groups.size() > 1);
    m_diff->showComparisons(repository(), groups);
}

void FileHistoryWindow::showFile()
{
    const std::optional<Commit> commit = m_grid->selectedCommit();
    const QString wanted = commit && m_tabs->currentWidget() == m_viewer ? commit->id : QString();
    if (wanted == m_viewedCommit) {
        return;
    }
    m_viewedCommit = wanted;
    m_findingFile.cancel();
    m_contents->clear();
    if (wanted.isEmpty()) {
        return;
    }
    const FileRevision file{.commit = wanted, .path = pathInSelectedCommit()};
    m_findingFile = repository()->loadTreeFile(file, [this, path = file.path](const std::expected<std::optional<TreeFile>, GitError> &result) {
        if (!result) {
            m_viewedCommit.clear();
            showError(i18n("The file could not be read."), result.error());
        } else if (!*result) {
            m_viewer->showNotice(i18n("This commit deleted “%1”.", pathText(path)));
        } else {
            m_contents->show(repository(), **result);
        }
    });
}
