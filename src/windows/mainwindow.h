#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <KMainWindow>

#include <memory>

class CommandRegistry;
class CommitView;
class KMessageWidget;
class QLabel;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class RevisionGrid;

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
    /// Reads the open repository again.
    void refresh();

    /// The open repository, or null.
    std::shared_ptr<Repository> repository() const;
    /// Where HEAD was at the last refresh.
    const Head &head() const;

    CommandRegistry *commands() const;
    RevisionGrid *revisionGrid() const;
    CommitView *commitView() const;

    /// The panel left of the grid. It passes focus on to its content.
    QWidget *leftPanel() const;
    /// Fills the left panel, replacing what it held. The window takes ownership.
    void setLeftPanelContent(QWidget *content);
    /// Whether the left panel is switched on. The setting is remembered.
    bool isLeftPanelShown() const;
    void setLeftPanelShown(bool shown);

    /// The tabs below the grid. A feature adds its own with addTab().
    QTabWidget *detailTabs() const;
    /// Brings one of the tabs to the front and gives it focus.
    void showDetailTab(QWidget *tab);

    /// Shows a failure in the banner above the panels until it is closed or superseded.
    void showError(const QString &message, const GitError &error = {});

Q_SIGNALS:
    /// Another repository was opened. Panels should drop what they show and their requests.
    void repositoryChanged();
    /// The state of HEAD was read, after opening and on every refresh. Panels should reload.
    void refreshed();
    void leftPanelShownChanged(bool shown);

private:
    void setRepository(const std::shared_ptr<Repository> &repository);
    void updateTitle();
    QWidget *createPanels();
    void restoreLayout();
    void saveLayout() const;

    CommandRegistry *m_commands;
    KMessageWidget *m_message;
    QStackedWidget *m_pages;
    QLabel *m_startPage;
    RevisionGrid *m_grid;
    CommitView *m_commitView;
    QTabWidget *m_detailTabs;
    QWidget *m_leftPanel;
    QSplitter *m_mainSplitter;
    QSplitter *m_detailSplitter;

    std::shared_ptr<Repository> m_repository;
    Head m_head;
    Request m_opening;
    Request m_refreshing;
};
