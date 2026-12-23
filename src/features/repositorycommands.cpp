#include "features/features.h"

#include "app/commandregistry.h"
#include "app/recentrepositories.h"
#include "windows/mainwindow.h"

#include <KActionCollection>
#include <KLocalizedString>

#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>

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

/// The recent repositories except the open one, which there is no point in switching to.
QStringList otherRecentRepositories(const MainWindow *window)
{
    QStringList roots = RecentRepositories::list();
    if (const auto repository = window->repository()) {
        roots.removeAll(repository->root());
    }
    return roots;
}

void fillRecentMenu(QMenu *menu, MainWindow *window)
{
    // The start view lists the rest.
    constexpr int maximumEntries = 10;
    constexpr int maximumPathCharacters = 60;

    menu->clear();
    const QStringList roots = otherRecentRepositories(window).mid(0, maximumEntries);
    for (const QString &root : roots) {
        const int pathWidth = menu->fontMetrics().averageCharWidth() * maximumPathCharacters;
        const QString path = menu->fontMetrics().elidedText(root, Qt::ElideMiddle, pathWidth);
        QString text = i18nc("@action:inmenu repository name [path]", "%1 [%2]", QFileInfo(root).fileName(), path);
        text.replace(QLatin1Char('&'), QLatin1String("&&"));
        QAction *entry = menu->addAction(QIcon::fromTheme(QStringLiteral("folder-git")), text);
        entry->setToolTip(root);
        QObject::connect(entry, &QAction::triggered, window, [window, root] {
            window->openRecentRepository(root);
        });
    }
}

void addRecentMenu(MainWindow *window)
{
    auto *menu = new QMenu(window);
    menu->setToolTipsVisible(true);
    // Filling it only when it opens keeps it current, even when another instance changes the list.
    QObject::connect(menu, &QMenu::aboutToShow, window, [menu, window] {
        fillRecentMenu(menu, window);
    });
    QAction *action = window->commands()->add({
        .id = QStringLiteral("repository.recent"),
        .text = i18nc("@action", "Recent Repositories"),
        .icon = QStringLiteral("document-open-recent"),
        .shortcuts = {},
        .menu = MenuId::Repository,
        .section = 0,
        .run = [] {},
        .isAvailable = [window] { return !otherRecentRepositories(window).isEmpty(); },
    });
    action->setMenu(menu);
    KActionCollection::setShortcutsConfigurable(action, false);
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
    addRecentMenu(window);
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
