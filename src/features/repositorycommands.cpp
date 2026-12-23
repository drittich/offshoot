#include "features/features.h"

#include "app/commandregistry.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QFileDialog>

namespace
{
void chooseRepository(MainWindow *window)
{
    auto *dialog = new QFileDialog(window, i18nc("@title:window", "Open Repository"));
    dialog->setObjectName(QStringLiteral("openRepositoryDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFileMode(QFileDialog::Directory);
    dialog->setOption(QFileDialog::ShowDirsOnly);
    if (const auto repository = window->repository()) {
        dialog->setDirectory(repository->root());
    }
    QObject::connect(dialog, &QFileDialog::fileSelected, window, &MainWindow::openRepository);
    dialog->open();
}
}

void addRepositoryCommands(MainWindow *window)
{
    CommandRegistry *commands = window->commands();

    commands->add({
        .id = QStringLiteral("repository.open"),
        .text = i18nc("@action", "&Open Repository…"),
        .icon = QStringLiteral("document-open-folder"),
        .shortcuts = {Qt::CTRL | Qt::Key_O},
        .menu = MenuId::Repository,
        .section = 0,
        .inToolBar = true,
        .run = [window] { chooseRepository(window); },
        .isAvailable = {},
    });
    commands->add({
        .id = QStringLiteral("repository.refresh"),
        .text = i18nc("@action", "&Refresh"),
        .icon = QStringLiteral("view-refresh"),
        .shortcuts = {Qt::Key_F5},
        .menu = MenuId::Repository,
        .section = 0,
        .inToolBar = true,
        .run = [window] { window->refresh(); },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
    commands->add({
        .id = QStringLiteral("repository.close"),
        .text = i18nc("@action", "&Close Repository"),
        .icon = QStringLiteral("document-close"),
        .shortcuts = {Qt::CTRL | Qt::Key_W},
        .menu = MenuId::Repository,
        .section = 0,
        .run = [window] { window->closeRepository(); },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
    commands->add({
        .id = QStringLiteral("application.quit"),
        .text = i18nc("@action", "&Quit"),
        .icon = QStringLiteral("application-exit"),
        .shortcuts = {Qt::CTRL | Qt::Key_Q},
        .menu = MenuId::Repository,
        .section = 100,
        .run = [window] { window->close(); },
        .isAvailable = {},
    });
}
