#pragma once

#include "repository/repository.h"

#include <QObject>

class CommandRegistry;
class DiffPanel;
class FileList;
class MainWindow;
class QWidget;

/**
 * A window's commands that stage, unstage and discard uncommitted changes: the selected files, or lines and hunks of the diff
 * shown. Discarding asks first.
 */
class StagingCommands : public QObject
{
    Q_OBJECT

public:
    struct Context {
        MainWindow *mainWindow;
        /// Where the user works, over which questions and failures appear.
        QWidget *window;
        CommandRegistry *commands;
        /// The lists of unstaged and of staged files. They can be the same one, which shows either of them at a time.
        FileList *unstaged;
        FileList *staged;
        /// Shows the selected file's diff.
        DiffPanel *diff;
    };

    /// Adds the commands to the window.
    explicit StagingCommands(const Context &context);

    /// The commands for the selected files in the order to show them in a menu. Those for lines are in the diff's own menu.
    static QStringList unstagedFileCommandIds();
    static QStringList stagedFileCommandIds();

    /// Notes the state of unstaged files on disk. Call it before their diffs are read, so that discarding them notices any
    /// change since.
    void noteShownFiles(const QList<ChangedFile> &files);

    /// If some of the files are in conflict, this can ask first.
    void stage(const QList<ChangedFile> &files);
    void unstage(const QList<ChangedFile> &files);

private:
    void addFileCommands();
    void addLineCommands();

    /// Whether a comparison shows the changes that an action applies to.
    bool appliesTo(LineAction action, const Comparison &comparison) const;
    /// The list of files that an action applies to.
    FileList *listFor(LineAction action) const;
    /// The selected files that an action applies to.
    QList<ChangedFile> selectedFiles(LineAction action) const;
    void discardFiles(const QList<ChangedFile> &files);

    /// Whether the diff shown lets the action change some of its lines.
    bool canChangeLines(LineAction action) const;
    /// Stages, unstages or, after asking, discards lines of the diff shown.
    void changeLines(LineAction action, const QList<int> &lines);
    /// Notices when lines are selected or no longer are.
    void updateLineSelection();

    Context m_context;
    FileStamps m_stamps;
    bool m_hasSelectedChanges = false;
    bool m_hasHunkChanges = false;
};
