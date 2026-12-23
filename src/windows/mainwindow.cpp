#include "windows/mainwindow.h"

#include "app/appinfo.h"
#include "app/commandregistry.h"
#include "features/features.h"
#include "views/commitview.h"
#include "views/revisiongrid.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KMessageWidget>
#include <KSharedConfig>

#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : KMainWindow(parent)
    , m_commands(new CommandRegistry(this))
    , m_message(new KMessageWidget)
    , m_pages(new QStackedWidget)
    , m_startPage(new QLabel(i18n("No repository is open.\nChoose Open Repository from the Repository menu to start.")))
    , m_grid(new RevisionGrid)
    , m_commitView(new CommitView)
    , m_detailTabs(new QTabWidget)
    , m_leftPanel(new QWidget)
    , m_mainSplitter(new QSplitter(Qt::Horizontal))
    , m_detailSplitter(new QSplitter(Qt::Vertical))
{
    // launchMainWindow's caller owns the window, so closing must not delete it as well.
    setAttribute(Qt::WA_DeleteOnClose, false);
    setObjectName(QStringLiteral("mainWindow"));

    m_message->setObjectName(QStringLiteral("messageBanner"));
    m_message->setMessageType(KMessageWidget::Error);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->hide();

    m_startPage->setObjectName(QStringLiteral("startPage"));
    m_startPage->setAlignment(Qt::AlignCenter);
    m_startPage->setWordWrap(true);

    m_pages->addWidget(m_startPage);
    m_pages->addWidget(createPanels());

    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_message);
    layout->addWidget(m_pages, 1);
    setCentralWidget(central);

    connect(m_grid, &RevisionGrid::loadFailed, this, [this](const GitError &error) {
        showError(i18n("The history could not be read."), error);
    });

    resize(1100, 700);
    restoreLayout();
    connect(m_grid, &RevisionGrid::selectedCommitChanged, m_commands, &CommandRegistry::updateAvailability);
    connect(m_grid, &RevisionGrid::contextMenuRequested, this, [this](const QPoint &position) {
        m_commands->menu(MenuId::Commit)->popup(position);
    });

    addFeatures(this);
    updateTitle();
    setAutoSaveSettings(QStringLiteral("MainWindow"));
}

MainWindow::~MainWindow()
{
    saveLayout();
}

QWidget *MainWindow::createPanels()
{
    m_leftPanel->setObjectName(QStringLiteral("leftPanel"));
    m_leftPanel->setAccessibleName(i18n("Left panel"));
    m_leftPanel->setFocusPolicy(Qt::StrongFocus);
    m_leftPanel->setBackgroundRole(QPalette::Base);
    m_leftPanel->setAutoFillBackground(true);
    auto *leftLayout = new QVBoxLayout(m_leftPanel);
    leftLayout->setContentsMargins({});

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
    m_mainSplitter->addWidget(m_leftPanel);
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
    restoreSizes(m_mainSplitter, "MainSplitter", {220, 880});
    restoreSizes(m_detailSplitter, "DetailSplitter", {340, 300});
    m_leftPanel->setVisible(layoutSettings().readEntry("ShowLeftPanel", true));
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

void MainWindow::setRepository(const std::shared_ptr<Repository> &repository)
{
    m_repository = repository;
    m_head = {};
    m_grid->clear();
    m_pages->setCurrentWidget(m_mainSplitter);
    m_grid->setFocus();
    updateTitle();
    m_commands->updateAvailability();
    Q_EMIT repositoryChanged();
    refresh();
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

CommandRegistry *MainWindow::commands() const
{
    return m_commands;
}

RevisionGrid *MainWindow::revisionGrid() const
{
    return m_grid;
}

CommitView *MainWindow::commitView() const
{
    return m_commitView;
}

QWidget *MainWindow::leftPanel() const
{
    return m_leftPanel;
}

void MainWindow::setLeftPanelContent(QWidget *content)
{
    QLayout *layout = m_leftPanel->layout();
    while (QLayoutItem *old = layout->takeAt(0)) {
        delete old->widget();
        delete old;
    }
    layout->addWidget(content);
    m_leftPanel->setFocusProxy(content);
}

bool MainWindow::isLeftPanelShown() const
{
    return !m_leftPanel->isHidden();
}

void MainWindow::setLeftPanelShown(bool shown)
{
    if (shown == isLeftPanelShown()) {
        return;
    }
    if (!shown && m_leftPanel->isAncestorOf(focusWidget())) {
        m_grid->setFocus();
    }
    m_leftPanel->setVisible(shown);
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

void MainWindow::showError(const QString &message, const GitError &error)
{
    QStringList lines{message};
    if (!error.command.isEmpty()) {
        lines << error.command;
    }
    if (!error.output.isEmpty()) {
        lines << error.output;
    }
    m_message->setText(lines.join(QLatin1Char('\n')));
    m_message->show();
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
