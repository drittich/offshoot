#pragma once

#include "git/request.h"
#include "windows/secondarywindow.h"

class CommitView;
class DiffPanel;
class FileContents;
class FileViewer;
class QSplitter;
class QTabWidget;
class RevisionGrid;

/**
 * The commits that changed one file, above tabs about the selected one.
 *
 * The file may have had other names. pathInSelectedCommit() is the one to use for the selected commit.
 */
class FileHistoryWindow : public SecondaryWindow
{
    Q_OBJECT

public:
    FileHistoryWindow(MainWindow *mainWindow, const FileRevision &file);
    ~FileHistoryWindow() override;

private:
    QWidget *createContents();
    void addCommands();
    void showTab(QWidget *tab);
    void moveThroughTabs(int step);

    /// Reads the history again.
    void reload();
    /// The file's path in the selected commit, or empty if none is selected.
    QByteArray pathInSelectedCommit() const;
    void showSelectedCommit();
    /// Compares the file with its version in each parent.
    void showDiff();
    /// Reads the whole file, unless the View tab is hidden or already shows it.
    void showFile();
    void updateTitle();

    /// Where the window was opened from.
    FileRevision m_file;
    FileHistory m_history;

    RevisionGrid *m_grid;
    QTabWidget *m_tabs;
    CommitView *m_commitView;
    DiffPanel *m_diff;
    /// The View tab.
    FileViewer *m_viewer;
    FileContents *m_contents;
    /// The grid above the tabs.
    QSplitter *m_splitter;

    Request m_loading;
    Request m_loadingRefs;
    Request m_findingFile;
    /// The commit whose file the View tab shows or is reading, or empty.
    QString m_viewedCommit;
};
