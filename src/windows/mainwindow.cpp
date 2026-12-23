#include "windows/mainwindow.h"

#include "app/appinfo.h"
#include "app/commandregistry.h"
#include "app/recentrepositories.h"
#include "features/features.h"
#include "repository/pathtext.h"
#include "views/commitview.h"
#include "views/diffpanel.h"
#include "views/filetree.h"
#include "views/operationnotice.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "views/startview.h"
#include "windows/actionrunner.h"
#include "windows/secondarywindow.h"
#include "windows/viewercommands.h"
#include "windows/windowsizes.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KMessageWidget>
#include <KSharedConfig>

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

MainWindow::MainWindow(QWidget *parent)
    : KMainWindow(parent)
    , m_commands(new CommandRegistry(this))
    , m_actions(new ActionRunner(this))
    , m_viewerCommands(new ViewerCommands(m_commands))
    , m_message(new KMessageWidget)
    , m_operationNotice(new OperationNotice)
    , m_pages(new QStackedWidget)
    , m_startPage(new StartView)
    , m_grid(new RevisionGrid)
    , m_refsTree(new RefsTree)
    , m_commitView(new CommitView)
    , m_diffPanel(new DiffPanel)
    , m_fileTree(new FileTree)
    , m_detailTabs(new QTabWidget)
    , m_mainSplitter(new QSplitter(Qt::Horizontal))
    , m_detailSplitter(new QSplitter(Qt::Vertical))
{
    setObjectName(QStringLiteral("mainWindow"));

    m_message->setObjectName(QStringLiteral("messageBanner"));
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->hide();

    m_startPage->setObjectName(QStringLiteral("startPage"));
    m_startPage->setRepositories(RecentRepositories::list());

    m_pages->addWidget(m_startPage);
    m_pages->addWidget(createPanels());

    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_message);
    layout->addWidget(m_operationNotice);
    layout->addWidget(m_pages, 1);
    setCentralWidget(central);

    connect(m_startPage, &StartView::repositoryChosen, this, &MainWindow::openRecentRepository);
    connect(m_grid, &RevisionGrid::loadFailed, this, [this](const GitError &error) {
        showError(i18n("The history could not be read."), error);
    });

    resizeToText(this, 138, 38);
    restoreLayout();
    connect(m_grid, &RevisionGrid::selectedCommitChanged, m_commands, &CommandRegistry::updateAvailability);
    connect(m_grid, &RevisionGrid::contextMenuRequested, this, [this](const QPoint &position) {
        m_commands->menu(MenuId::Commit)->popup(position);
    });

    connect(m_actions, &ActionRunner::finished, this, [this](bool succeeded, bool cancelled) {
        if (!m_isClosing) {
            return;
        }
        // After a failure the window stays open to show it.
        if (!succeeded && !cancelled) {
            stopClosing();
        } else if (m_actions->isRunning()) {
            showClosing(); // Another change belongs to this one. The refresh has hidden the message.
        } else {
            m_isClosing = false;
            close();
        }
    });
    connect(m_actions, &ActionRunner::nextHeldUp, this, &MainWindow::stopClosing);

    addFeatures(this);
    updateTitle();
    setAutoSaveSettings(QStringLiteral("MainWindow"));
}

MainWindow::~MainWindow()
{
    // They use this window until they are gone.
    qDeleteAll(std::exchange(m_secondaryWindows, {}));
    saveLayout();
}

QWidget *MainWindow::createPanels()
{
    m_refsTree->setObjectName(QStringLiteral("leftPanel"));

    m_detailTabs->setObjectName(QStringLiteral("detailTabs"));
    m_detailTabs->setDocumentMode(true);
    m_detailTabs->addTab(m_commitView, QIcon::fromTheme(QStringLiteral("vcs-commit")), i18nc("@title:tab", "Commit"));

    m_detailSplitter->setObjectName(QStringLiteral("detailSplitter"));
    m_detailSplitter->setChildrenCollapsible(false);
    m_detailSplitter->addWidget(m_grid);
    m_detailSplitter->addWidget(m_detailTabs);
    m_detailSplitter->setStretchFactor(0, 1);
    m_detailSplitter->setStretchFactor(1, 1);

    m_mainSplitter->setObjectName(QStringLiteral("mainSplitter"));
    m_mainSplitter->setChildrenCollapsible(false);
    m_mainSplitter->addWidget(m_refsTree);
    m_mainSplitter->addWidget(m_detailSplitter);
    m_mainSplitter->setStretchFactor(1, 1);
    return m_mainSplitter;
}

namespace
{
KConfigGroup layoutSettings()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("Layout"));
}

void restoreSizes(QSplitter *splitter, const char *key, const QList<int> &defaults)
{
    splitter->setSizes(defaults);
    splitter->restoreState(layoutSettings().readEntry(key, QByteArray()));
}
}

void MainWindow::restoreLayout()
{
    restoreSizes(m_mainSplitter, "MainSplitter", {textWidth(this, 31), textWidth(this, 107)});
    restoreSizes(m_detailSplitter, "DetailSplitter", {textHeight(this, 19), textHeight(this, 17)});
    m_refsTree->setVisible(layoutSettings().readEntry("ShowLeftPanel", true));
}

void MainWindow::saveLayout() const
{
    KConfigGroup settings = layoutSettings();
    settings.writeEntry("MainSplitter", m_mainSplitter->saveState());
    settings.writeEntry("DetailSplitter", m_detailSplitter->saveState());
    settings.writeEntry("ShowLeftPanel", isLeftPanelShown());
}

void MainWindow::openRepository(const QString &path)
{
    const QString absolutePath = QDir::cleanPath(QDir::current().absoluteFilePath(path));
    m_message->hide();
    m_opening.cancel();
    if (!QFileInfo(absolutePath).isDir()) {
        showError(i18n("“%1” could not be opened because there is no such folder.", absolutePath));
        return;
    }
    m_opening = Repository::open(absolutePath, [this, absolutePath](const std::expected<std::shared_ptr<Repository>, GitError> &result) {
        if (result) {
            setRepository(*result);
        } else {
            showError(i18n("“%1” could not be opened as a Git repository.", absolutePath), result.error());
        }
    });
}

void MainWindow::openRecentRepository(const QString &root)
{
    m_message->hide();
    m_opening.cancel();
    if (!QFileInfo(root).isDir()) {
        offerRemoval(root, i18n("“%1” no longer exists.", root));
        return;
    }
    m_opening = Repository::open(root, [this, root](const std::expected<std::shared_ptr<Repository>, GitError> &result) {
        if (!result) {
            offerRemoval(root, i18n("“%1” could not be opened as a Git repository.", root), result.error());
        } else if (QFileInfo((*result)->root()).canonicalFilePath() != QFileInfo(root).canonicalFilePath()) {
            // Git found a repository further up, which isn't the one the user chose.
            offerRemoval(root, i18n("“%1” is no longer a Git repository.", root));
        } else {
            setRepository(*result);
        }
    });
}

void MainWindow::openWorktree(const Worktree &worktree)
{
    m_message->hide();
    m_opening.cancel();
    const auto fail = [this, name = pathText(worktree.path)](const QString &reason, const GitError &error = {}) {
        const QString failure = i18n("The worktree “%1” could not be opened.", name);
        showError(reason.isEmpty() ? failure : failure + QLatin1Char('\n') + reason, error);
    };

    const QString path = QFile::decodeName(worktree.path);
    if (QFile::encodeName(path) != worktree.path) {
        fail(i18n("Its path isn't valid UTF-8, which this application can't open. You can rename the folder with “git worktree move”."));
        return;
    }
    if (!QFileInfo(path).isDir()) {
        QString reason = i18n("Its folder is missing.");
        if (worktree.isLocked) {
            reason += QLatin1Char('\n')
                + (worktree.lockReason.isEmpty() ? i18n("The worktree is locked, so the folder may only be unavailable, as on a drive that isn't connected.")
                                                 : i18n("The worktree is locked with this reason: %1", worktree.lockReason));
        }
        fail(reason);
        return;
    }
    m_opening = Repository::open(path, [this, fail, path, isMain = worktree.isMain](const std::expected<std::shared_ptr<Repository>, GitError> &result) {
        if (!result) {
            fail({}, result.error());
        } else if (!isMain && QFileInfo((*result)->root()).canonicalFilePath() != QFileInfo(path).canonicalFilePath()) {
            // Git found a repository further up.
            fail(i18n("Its folder is no longer connected to the repository. “git worktree repair” may be able to restore it."));
        } else if (!(*result)->hasWorkTree()) {
            // Git lists the Git directory if it is separate from the main worktree.
            fail(i18n("Git doesn't know its folder, only where its Git directory is. Use Open Repository to choose the folder."));
        } else {
            setRepository(*result);
        }
    });
}

void MainWindow::offerRemoval(const QString &root, const QString &message, const GitError &error)
{
    auto *remove = new QAction(QIcon::fromTheme(QStringLiteral("list-remove")), i18nc("@action:button", "Remove from List"), this);
    connect(remove, &QAction::triggered, this, [this, root] {
        RecentRepositories::remove(root);
        m_startPage->setRepositories(RecentRepositories::list());
        m_commands->updateAvailability();
        m_message->hide();
    });
    showError(message, error, remove);
}

void MainWindow::setRepository(const std::shared_ptr<Repository> &repository)
{
    m_repository = repository;
    RecentRepositories::add(repository->root());
    m_head = {};
    m_grid->clear();
    m_pages->setCurrentWidget(m_mainSplitter);
    m_grid->setFocus();
    updateTitle();
    m_commands->updateAvailability();
    Q_EMIT repositoryChanged();
    refresh();
}

void MainWindow::closeRepository()
{
    RecentRepositories::clearLastOpen();
    m_opening.cancel();
    m_refreshing.cancel();
    m_message->hide();
    m_repository.reset();
    m_head = {};
    m_grid->clear();
    m_startPage->setRepositories(RecentRepositories::list());
    m_pages->setCurrentWidget(m_startPage);
    m_startPage->setFocus();
    updateTitle();
    m_commands->updateAvailability();
    Q_EMIT repositoryChanged();
}

void MainWindow::refresh()
{
    if (!m_repository) {
        return;
    }
    m_message->hide();
    m_refreshing = m_repository->loadHead([this](const std::expected<Head, GitError> &result) {
        if (!result) {
            showError(i18n("The repository could not be read."), result.error());
            return;
        }
        m_head = *result;
        updateTitle();
        m_grid->load(m_repository, m_head);
        m_commands->updateAvailability();
        Q_EMIT refreshed();
    });
}

std::shared_ptr<Repository> MainWindow::repository() const
{
    return m_repository;
}

const Head &MainWindow::head() const
{
    return m_head;
}

bool MainWindow::hasWorkTree() const
{
    return m_repository && m_repository->hasWorkTree();
}

bool MainWindow::canAddCommits() const
{
    return hasWorkTree() && !m_head.commit.isEmpty() && m_operationNotice->operation().kind == Operation::Kind::None;
}

bool MainWindow::hasRemotes() const
{
    return !m_refsTree->refs().remotes.isEmpty();
}

bool MainWindow::queryClose()
{
    if (!m_actions->isRunning()) {
        return std::ranges::all_of(QList(m_secondaryWindows), [](const QPointer<SecondaryWindow> &window) {
            return !window || window->close();
        });
    }
    m_isClosing = true;
    showClosing();
    return false;
}

void MainWindow::stopClosing()
{
    if (std::exchange(m_isClosing, false)) {
        m_message->hide();
    }
}

void MainWindow::showClosing()
{
    QAction *cancel = nullptr;
    if (m_actions->canCancel()) {
        cancel = new QAction(QIcon::fromTheme(QStringLiteral("dialog-cancel")), i18nc("@action:button", "Cancel and Close"), this);
        cancel->setObjectName(QStringLiteral("cancelAndClose"));
        connect(cancel, &QAction::triggered, m_actions, &ActionRunner::cancel);
    }
    showError(i18n("Git is still changing the repository. The window will close when it has finished."), {}, cancel);
    m_message->setMessageType(KMessageWidget::Information);
}

void MainWindow::addNotice(QWidget *notice)
{
    qobject_cast<QVBoxLayout *>(centralWidget()->layout())->insertWidget(0, notice);
}

void MainWindow::addSecondaryWindow(SecondaryWindow *window)
{
    m_secondaryWindows.removeAll(nullptr);
    m_secondaryWindows.append(window);
}

ActionRunner *MainWindow::actions() const
{
    return m_actions;
}

CommandRegistry *MainWindow::commands() const
{
    return m_commands;
}

ViewerCommands *MainWindow::viewerCommands() const
{
    return m_viewerCommands;
}

RevisionGrid *MainWindow::revisionGrid() const
{
    return m_grid;
}

CommitView *MainWindow::commitView() const
{
    return m_commitView;
}

DiffPanel *MainWindow::diffPanel() const
{
    return m_diffPanel;
}

FileTree *MainWindow::fileTree() const
{
    return m_fileTree;
}

bool MainWindow::isLeftPanelShown() const
{
    return !m_refsTree->isHidden();
}

void MainWindow::setLeftPanelShown(bool shown)
{
    if (shown == isLeftPanelShown()) {
        return;
    }
    if (!shown && m_refsTree->isAncestorOf(focusWidget())) {
        m_grid->setFocus();
    }
    m_refsTree->setVisible(shown);
    Q_EMIT leftPanelShownChanged(shown);
}

QTabWidget *MainWindow::detailTabs() const
{
    return m_detailTabs;
}

void MainWindow::showDetailTab(QWidget *tab)
{
    m_detailTabs->setCurrentWidget(tab);
    tab->setFocus(Qt::ShortcutFocusReason);
}

OperationNotice *MainWindow::operationNotice() const
{
    return m_operationNotice;
}

RefsTree *MainWindow::refsTree() const
{
    return m_refsTree;
}

void MainWindow::showError(const QString &message, const GitError &error, QAction *remedy)
{
    QStringList lines{message};
    if (!error.command.isEmpty()) {
        lines << error.command;
    }
    if (!error.output.isEmpty()) {
        lines << error.output;
    }
    if (m_remedy) {
        m_message->removeAction(m_remedy);
        m_remedy->deleteLater();
    }
    m_remedy = remedy;
    if (m_remedy) {
        m_message->addAction(m_remedy);
    }
    m_message->setMessageType(KMessageWidget::Error);
    m_message->setText(lines.join(QLatin1Char('\n')));
    m_message->show();
}

void MainWindow::showSuccess(const QString &message)
{
    showError(message);
    m_message->setMessageType(KMessageWidget::Positive);
}

void MainWindow::updateTitle()
{
    // The desktop adds the application's name unless the title already ends with it.
    if (!m_repository) {
        setCaption(QString::fromLatin1(AppInfo::displayName));
    } else if (!m_head.branch.isEmpty()) {
        setCaption(i18nc("@title:window repository (branch)", "%1 (%2)", m_repository->name(), m_head.branch));
    } else if (!m_head.commit.isEmpty()) {
        setCaption(i18nc("@title:window repository (commit)", "%1 (detached HEAD at %2)", m_repository->name(), m_head.shortCommit));
    } else {
        setCaption(m_repository->name());
    }
}
