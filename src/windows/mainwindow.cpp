#include "windows/mainwindow.h"

#include "app/appinfo.h"
#include "app/commandregistry.h"
#include "app/recentrepositories.h"
#include "features/features.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "views/startview.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QSplitter>
#include <QStackedWidget>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : KMainWindow(parent)
    , m_commands(new CommandRegistry(this))
    , m_message(new KMessageWidget)
    , m_pages(new QStackedWidget)
    , m_startPage(new StartView)
    , m_grid(new RevisionGrid)
    , m_refsTree(new RefsTree)
    , m_repositoryPage(new QSplitter)
{
    setObjectName(QStringLiteral("mainWindow"));

    m_message->setObjectName(QStringLiteral("messageBanner"));
    m_message->setMessageType(KMessageWidget::Error);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->hide();

    m_startPage->setObjectName(QStringLiteral("startPage"));
    m_startPage->setRepositories(RecentRepositories::list());

    m_pages->addWidget(m_startPage);
    m_repositoryPage->addWidget(m_refsTree);
    m_repositoryPage->addWidget(m_grid);
    m_repositoryPage->setStretchFactor(1, 1);
    m_repositoryPage->setSizes({250, 850});
    m_pages->addWidget(m_repositoryPage);

    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_message);
    layout->addWidget(m_pages, 1);
    setCentralWidget(central);

    connect(m_startPage, &StartView::repositoryChosen, this, &MainWindow::openRecentRepository);
    connect(m_grid, &RevisionGrid::loadFailed, this, [this](const GitError &error) {
        showError(i18n("The history could not be read."), error);
    });

    addFeatures(this);
    updateTitle();
    resize(1100, 700);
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
    m_pages->setCurrentWidget(m_repositoryPage);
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

CommandRegistry *MainWindow::commands() const
{
    return m_commands;
}

RevisionGrid *MainWindow::revisionGrid() const
{
    return m_grid;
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
