#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <KMainWindow>

#include <QPointer>

#include <memory>

class ActionRunner;
class CommandRegistry;
class CommitView;
class DiffPanel;
class FileTree;
class KMessageWidget;
class OperationNotice;
class QAction;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class RefsTree;
class RevisionGrid;
class SecondaryWindow;
class StartView;
class ViewerCommands;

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
    ~MainWindow() override;

    /// Opens the repository containing @p path. If there is none, says so and keeps the current one.
    void openRepository(const QString &path);
    /// Opens a repository from the recent list. If it is gone, says so and offers to remove it from the list.
    void openRecentRepository(const QString &root);
    /// Opens another worktree of the open repository. If that isn't possible, says why and keeps the current one.
    void openWorktree(const Worktree &worktree);
    /// Closes the open repository and returns to the start view.
    void closeRepository();
    /// Reads the open repository again.
    void refresh();

    /// The open repository, or null.
    std::shared_ptr<Repository> repository() const;
    /// Where HEAD was at the last refresh.
    const Head &head() const;
    /// Whether a repository with a working tree is open.
    bool hasWorkTree() const;
    /// Whether commits can be added to HEAD: there is a working tree and a commit, and no merge, rebase or the like is unfinished.
    bool canAddCommits() const;
    bool hasRemotes() const;

    CommandRegistry *commands() const;
    /// Runs everything that changes the repository.
    ActionRunner *actions() const;
    /// The keys and context menu that every text viewer needs.
    ViewerCommands *viewerCommands() const;
    RevisionGrid *revisionGrid() const;
    CommitView *commitView() const;
    /// The Diff tab.
    DiffPanel *diffPanel() const;
    /// The File tree tab.
    FileTree *fileTree() const;

    /// The notice about an unfinished merge, rebase or similar, which knows what it is.
    OperationNotice *operationNotice() const;

    /// The left panel.
    RefsTree *refsTree() const;
    /// Whether the left panel is switched on. The setting is remembered.
    bool isLeftPanelShown() const;
    void setLeftPanelShown(bool shown);

    /// The tabs below the grid. A feature adds its own with addTab().
    QTabWidget *detailTabs() const;
    /// Brings one of the tabs to the front and gives it focus.
    void showDetailTab(QWidget *tab);

    /// Shows a failure in the banner above the panels until it is closed or superseded.
    /// @p remedy, if given, becomes a button beside it; the window takes ownership.
    void showError(const QString &message, const GitError &error = {}, QAction *remedy = nullptr);
    /// Shows in the same place what a command did, if the window doesn't make that obvious. The next refresh hides it.
    void showSuccess(const QString &message);

    /// Places a notice of a feature above everything else.
    void addNotice(QWidget *notice);

    /// Closes this window before the main one, which then waits if it refuses. SecondaryWindow calls this itself.
    void addSecondaryWindow(SecondaryWindow *window);

Q_SIGNALS:
    /// Another repository was opened, or the open one was closed and repository() is null. Panels should drop what they show and their requests.
    void repositoryChanged();
    /// The state of HEAD was read, after opening and on every refresh. Panels should reload.
    void refreshed();
    void leftPanelShownChanged(bool shown);

protected:
    bool queryClose() override;

private:
    void setRepository(const std::shared_ptr<Repository> &repository);
    void offerRemoval(const QString &root, const QString &message, const GitError &error = {});
    void updateTitle();
    /// Says that the window will close once the running change has finished.
    void showClosing();
    void stopClosing();
    QWidget *createPanels();
    void restoreLayout();
    void saveLayout() const;

    CommandRegistry *m_commands;
    ActionRunner *m_actions;
    ViewerCommands *m_viewerCommands;
    /// Close the window once the running change has succeeded.
    bool m_isClosing = false;
    KMessageWidget *m_message;
    OperationNotice *m_operationNotice;
    QStackedWidget *m_pages;
    QAction *m_remedy = nullptr;
    StartView *m_startPage;
    RevisionGrid *m_grid;
    RefsTree *m_refsTree;
    CommitView *m_commitView;
    DiffPanel *m_diffPanel;
    FileTree *m_fileTree;
    QTabWidget *m_detailTabs;
    /// The left panel beside everything else.
    QSplitter *m_mainSplitter;
    /// The grid above the tabs.
    QSplitter *m_detailSplitter;

    std::shared_ptr<Repository> m_repository;
    Head m_head;
    Request m_opening;
    Request m_refreshing;
    QList<QPointer<SecondaryWindow>> m_secondaryWindows;
};
