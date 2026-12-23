#pragma once

#include "git/request.h"
#include "windows/secondarywindow.h"

#include <optional>

class DiffPanel;
class FileList;
class FileTools;
class QLabel;
class QPlainTextEdit;
class QSplitter;

/**
 * Where a commit is prepared: the unstaged and staged files, the diff of the selected one, and the message.
 *
 * It reads the files again whenever the main window refreshes, and so after every change.
 */
class CommitWindow : public SecondaryWindow
{
    Q_OBJECT

public:
    explicit CommitWindow(MainWindow *mainWindow);
    ~CommitWindow() override;

protected:
    bool queryClose() override;

private:
    QWidget *createContents();
    void addCommands();
    void addFileCommands();
    /// The commands for lines and hunks, which are in the diff's context menu.
    void addLineCommands();
    QWidget *createButtons(const QStringList &commandIds);
    void restoreLayout();

    /// The files that Stage All takes: those shown, except files in conflict, which are staged only one by one.
    QList<ChangedFile> stageableFiles() const;
    void stage(const QList<ChangedFile> &files);
    void unstage(const QList<ChangedFile> &files);
    void ignoreSelected();
    /// Asks first.
    void discardFiles(const QList<ChangedFile> &files);

    /// Whether the diff shown lets the action change some of its lines.
    bool canChangeLines(LineAction action) const;
    /// Stages, unstages or, after asking, discards lines of the diff shown.
    void changeLines(LineAction action, const QList<int> &lines);
    /// Notices when lines are selected or no longer are.
    void updateLineSelection();

    void loadTemplate();
    /// The message as it will be committed.
    QString message() const;
    /// Why nothing can be committed now, in words for the user. Empty if it can.
    QString commitProblem() const;
    void updateCommitState();
    void commit();

    /// Reads the files again.
    void reload();
    void showHead();
    void showStatus(const WorkingTreeStatus &status);
    /// Shows the diff of the file selected in one of the two lists.
    void showSelectedFile(FileList *list);

    FileList *m_unstaged;
    FileList *m_staged;
    /// The list that the diff shown belongs to.
    FileList *m_shownList;
    QLabel *m_diffTitle;
    DiffPanel *m_diff;
    FileTools *m_tools;
    QPlainTextEdit *m_message;
    QLabel *m_hint;
    /// Stays while HEAD is detached.
    KMessageWidget *m_detachedWarning;

    /// The lists beside the diff and message.
    QSplitter *m_mainSplitter;
    /// The unstaged files above the staged ones.
    QSplitter *m_listSplitter;
    /// The diff above the message.
    QSplitter *m_messageSplitter;

    Request m_loadingFiles;
    Request m_loadingTemplate;
    /// Not set until it has been read.
    std::optional<WorkingTreeStatus> m_status;
    /// The state of the unstaged files on disk before their diffs were read.
    FileStamps m_stamps;
    bool m_hasSelectedChanges = false;
    bool m_hasHunkChanges = false;
    CommitTemplate m_template;
    bool m_isMerging = false;
    bool m_isCommitting = false;
};
