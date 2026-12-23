#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <KMainWindow>

#include <memory>

class CommandRegistry;
class KMessageWidget;
class QAction;
class QStackedWidget;
class QSplitter;
class RefsTree;
class RevisionGrid;
class StartView;

/**
 * The application's main window: it owns the open repository and the panels that show it.
 *
 * Features live in their own files under features/ and use the public functions and signals here.
 */
class MainWindow : public KMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

    /// Opens the repository containing @p path. If there is none, says so and keeps the current one.
    void openRepository(const QString &path);
    /// Opens a repository from the recent list. If it is gone, says so and offers to remove it from the list.
    void openRecentRepository(const QString &root);
    /// Closes the open repository and returns to the start view.
    void closeRepository();
    /// Reads the open repository again.
    void refresh();

    /// The open repository, or null.
    std::shared_ptr<Repository> repository() const;
    /// Where HEAD was at the last refresh.
    const Head &head() const;

    CommandRegistry *commands() const;
    RevisionGrid *revisionGrid() const;
    RefsTree *refsTree() const;

    /// Shows a failure in the banner above the panels until it is closed or superseded.
    /// @p remedy, if given, becomes a button beside it; the window takes ownership.
    void showError(const QString &message, const GitError &error = {}, QAction *remedy = nullptr);

Q_SIGNALS:
    /// Another repository was opened, or the open one was closed and repository() is null. Panels should drop what they show and their requests.
    void repositoryChanged();
    /// The state of HEAD was read, after opening and on every refresh. Panels should reload.
    void refreshed();

private:
    void setRepository(const std::shared_ptr<Repository> &repository);
    void offerRemoval(const QString &root, const QString &message, const GitError &error = {});
    void updateTitle();

    CommandRegistry *m_commands;
    KMessageWidget *m_message;
    QStackedWidget *m_pages;
    QAction *m_remedy = nullptr;
    StartView *m_startPage;
    RevisionGrid *m_grid;
    RefsTree *m_refsTree;
    /// The refs tree beside the grid.
    QSplitter *m_repositoryPage;

    std::shared_ptr<Repository> m_repository;
    Head m_head;
    Request m_opening;
    Request m_refreshing;
};
