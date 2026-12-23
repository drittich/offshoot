#pragma once

#include "git/request.h"
#include "windows/secondarywindow.h"

class BlameView;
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
    /// @p workingPath is the file's path in the working directory, if that is what the user was looking at.
    explicit FileHistoryWindow(MainWindow *mainWindow, const FileRevision &file, const QByteArray &workingPath = {});
    ~FileHistoryWindow() override;

    /// Goes to the Blame tab. It shows the working directory if a path there was given, or else the selected commit.
    void showBlame();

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
    /// Finds out who changed each line, unless the Blame tab is hidden or already says so.
    void blame();
    void setBlamesWorkingDirectory(bool enabled);
    void updateTitle();

    /// Where the window was opened from.
    FileRevision m_file;
    FileHistory m_history;

    /// The file's path in the working directory, or empty if it isn't known.
    QByteArray m_workingPath;
    /// Whether the Blame tab is about the working directory rather than the selected commit.
    bool m_blamesWorkingDirectory = false;
    /// The commit selected last.
    QString m_selected;

    RevisionGrid *m_grid;
    QTabWidget *m_tabs;
    CommitView *m_commitView;
    DiffPanel *m_diff;
    /// The View tab.
    FileViewer *m_viewer;
    FileContents *m_contents;
    BlameView *m_blame;
    /// The grid above the tabs.
    QSplitter *m_splitter;

    Request m_loading;
    Request m_loadingRefs;
    Request m_findingFile;
    /// The commit whose file the View tab shows or is reading, or empty.
    QString m_viewedCommit;
};
