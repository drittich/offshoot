#include "windows/secondarywindow.h"

#include "app/commandregistry.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"
#include "windows/viewercommands.h"

#include <KLocalizedString>

#include <QVBoxLayout>

SecondaryWindow::SecondaryWindow(MainWindow *mainWindow)
    : m_mainWindow(mainWindow)
    , m_repository(mainWindow->repository())
    , m_commands(new CommandRegistry(this))
    , m_viewerCommands(new ViewerCommands(m_commands))
    , m_message(new KMessageWidget)
{
    // It isn't a child of the main window, because desktops keep such windows in front of their parent.
    mainWindow->addSecondaryWindow(this);

    m_message->setObjectName(QStringLiteral("messageBanner"));
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    m_message->hide();

    m_commands->add({
        .id = QStringLiteral("window.close"),
        .text = i18nc("@action", "&Close Window"),
        .icon = QStringLiteral("window-close"),
        .shortcuts = {Qt::CTRL | Qt::Key_W},
        .run = [this] { close(); },
        .isAvailable = {},
    });
    m_commands->setChangesAllowed(mainWindow->commands()->areChangesAllowed());
    connect(mainWindow->commands(), &CommandRegistry::changesAllowedChanged, m_commands, &CommandRegistry::setChangesAllowed);
    connect(mainWindow, &MainWindow::repositoryChanged, this, &QWidget::close);
}

MainWindow *SecondaryWindow::mainWindow() const
{
    return m_mainWindow;
}

std::shared_ptr<Repository> SecondaryWindow::repository() const
{
    return m_repository;
}

CommandRegistry *SecondaryWindow::commands() const
{
    return m_commands;
}

ViewerCommands *SecondaryWindow::viewerCommands() const
{
    return m_viewerCommands;
}

void SecondaryWindow::present()
{
    if (isMinimized()) {
        showNormal();
    } else {
        show();
    }
    raise();
    activateWindow();
}

void SecondaryWindow::showMessage(const QString &message, KMessageWidget::MessageType type)
{
    m_message->setMessageType(type);
    m_message->setText(message);
    m_message->show();
}

void SecondaryWindow::showError(const QString &message, const GitError &error)
{
    QStringList lines{message, error.command, error.output};
    lines.removeAll(QString());
    showMessage(lines.join(QLatin1Char('\n')), KMessageWidget::Error);
}

void SecondaryWindow::hideMessage()
{
    m_message->hide();
}

void SecondaryWindow::showInMainWindow(const QString &commit)
{
    m_mainWindow->revisionGrid()->selectCommit(commit);
    m_mainWindow->raise();
    m_mainWindow->activateWindow();
}

void SecondaryWindow::setContents(QWidget *contents)
{
    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_message);
    layout->addWidget(contents, 1);
    setCentralWidget(central);
}
