#pragma once

#include "git/request.h"
#include "windows/secondarywindow.h"

#include <functional>
#include <optional>

class DiffPanel;
class FileList;
class FileTools;
class MessageEditor;
class QCheckBox;
class QLabel;
class QMenu;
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

    /// Reads the message that the commit starts with, then calls @p done, whether it could be read or not.
    void loadMessage(const std::function<void()> &done);
    void showRecentMessages();
    void addRecentMessage(QMenu *menu, const QString &text);
    bool isAmending() const;
    /// Whether the last commit can be amended in the repository's present state.
    bool canAmend() const;
    /// Whether the message shown is the one for the commit that would be made.
    bool isMessageCurrent() const;
    /// Why nothing can be committed now, in words for the user. Empty if it can.
    QString commitProblem() const;
    void updateCommitState();
    /// Whether there is a branch to push and a remote to push it to.
    bool canPush() const;
    /// Asks first if that would amend a commit that is on a remote. With @p thenPush, pushes the branch once the commit exists.
    void commit(bool thenPush);
    /// Commits, if HEAD is still as in @p head.
    void runCommit(bool thenPush, const Head &head);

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
    MessageEditor *m_message;
    QCheckBox *m_amend;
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
    Request m_loadingMessage;
    Request m_loadingRecentMessages;
    /// Not set until it has been read.
    std::optional<WorkingTreeStatus> m_status;
    /// The last reason why the message couldn't be read, so that it isn't repeated after every change.
    QString m_messageError;
    /// The user has switched Amend since the message was last read.
    bool m_isSwitchingAmend = false;
    /// The state of the unstaged files on disk before their diffs were read.
    FileStamps m_stamps;
    bool m_hasSelectedChanges = false;
    bool m_hasHunkChanges = false;
    bool m_isMerging = false;
    bool m_isCommitting = false;
};
