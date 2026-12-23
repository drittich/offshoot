#include "features/features.h"

#include "app/commandregistry.h"
#include "views/commitview.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QTextCursor>

namespace
{
void showSelectedCommit(MainWindow *window)
{
    const RevisionGrid *grid = window->revisionGrid();
    if (const std::optional<Commit> commit = grid->selectedCommit()) {
        window->commitView()->showCommit(window->repository(), *commit, grid->childrenOf(commit->id));
    } else {
        window->commitView()->clearCommit();
    }
}

/// The tab's own menu: copies the selected text, or any of the commit's details.
void showCommitViewMenu(MainWindow *window, const QPoint &position)
{
    CommitView *view = window->commitView();
    auto *menu = new QMenu(view);
    menu->setObjectName(QStringLiteral("commitViewMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QAction *copySelection = menu->addAction(QIcon::fromTheme(QStringLiteral("edit-copy")), i18nc("@action", "Copy &Selected Text"), view, &QTextEdit::copy);
    copySelection->setEnabled(view->textCursor().hasSelection());
    menu->addSeparator();
    menu->addSection(i18nc("@title:menu", "Copy to Clipboard"));
    menu->addActions(window->commands()->menu(MenuId::CopyCommit)->actions());
    menu->popup(position);
}
}

void addCommitDetails(MainWindow *window)
{
    RevisionGrid *grid = window->revisionGrid();
    CommitView *view = window->commitView();
    QObject::connect(grid, &RevisionGrid::selectedCommitChanged, view, [window] {
        showSelectedCommit(window);
    });
    QObject::connect(view, &CommitView::commitActivated, grid, &RevisionGrid::selectCommit);
    QObject::connect(view, &CommitView::loadFailed, window, [window](const GitError &error) {
        window->showError(i18n("The commit's details could not be read."), error);
    });
    QObject::connect(view, &CommitView::contextMenuRequested, window, [window](const QPoint &position) {
        showCommitViewMenu(window, position);
    });

    CommandRegistry *commands = window->commands();
    const auto hasCommit = [grid] {
        return grid->selectedCommit().has_value();
    };
    commands->add({
        .id = QStringLiteral("commit.copyHash"),
        .text = i18nc("@action copy to clipboard", "Commit &Hash"),
        .description = i18nc("@action", "Copy Commit Hash"),
        .icon = QStringLiteral("edit-copy"),
        .shortcuts = {},
        .menu = MenuId::CopyCommit,
        .run = [grid] { QApplication::clipboard()->setText(grid->selectedCommit()->id); },
        .isAvailable = hasCommit,
    });

    // The history doesn't hold these, so they are read when asked for. A second copy replaces the first.
    const auto copying = std::make_shared<Request>();
    const auto addCopy = [=](const QString &id, const QString &text, const QString &description, const std::function<QString(const CommitDetails &)> &value) {
        commands->add({
            .id = id,
            .text = text,
            .description = description,
            .icon = {},
            .shortcuts = {},
            .menu = MenuId::CopyCommit,
            .run =
                [=] {
                    *copying = window->repository()->loadCommitDetails(grid->selectedCommit()->id, [=](const std::expected<CommitDetails, GitError> &result) {
                        if (result) {
                            QApplication::clipboard()->setText(value(*result));
                        } else {
                            window->showError(i18n("The commit's details could not be read."), result.error());
                        }
                    });
                },
            .isAvailable = hasCommit,
        });
    };
    addCopy(QStringLiteral("commit.copyMessage"), i18nc("@action copy to clipboard", "&Message"), i18nc("@action", "Copy Commit Message"), &CommitDetails::message);
    addCopy(QStringLiteral("commit.copyAuthor"), i18nc("@action copy to clipboard", "&Author"), i18nc("@action", "Copy Author"), [](const CommitDetails &details) {
        return CommitView::personText(details.author);
    });
    addCopy(QStringLiteral("commit.copyDate"), i18nc("@action copy to clipboard", "Author &Date"), i18nc("@action", "Copy Author Date"), [](const CommitDetails &details) {
        return CommitView::dateText(details.authorDate);
    });
}
