#pragma once

#include "repository/repository.h"
#include "windows/secondarywindow.h"

class DiffPanel;
class QAction;
class QLabel;
class QSplitter;
class QToolButton;
class QTreeWidget;

/// Stages files of which some are in conflict, which marks them as resolved. If any still contain conflict markers,
/// it asks first. @p origin is the window in which the user started it.
void stageResolved(MainWindow *window, const QList<ChangedFile> &files, QWidget *origin);

/**
 * Lists the files in conflict, names the two sides, and resolves them.
 *
 * It shows what the main window's OperationNotice read last, whatever the operation is, and closes when there is
 * nothing left to do.
 */
class ConflictWindow : public SecondaryWindow
{
    Q_OBJECT

public:
    explicit ConflictWindow(MainWindow *mainWindow);

private:
    QWidget *createContents();
    void addCommands();

    void showOperation();
    void showSelectedFile();
    void updateActions();
    QList<Conflict> selectedConflicts() const;

    void openMergeTool();
    void runMergeTool(const Conflict &conflict, const QString &tool);
    void useSide(ConflictSide side);
    void markResolved();

    Operation m_operation;
    QLabel *m_sides;
    QTreeWidget *m_files;
    QLabel *m_hint;
    DiffPanel *m_diff;
    QAction *m_mergeTool;
    QAction *m_useOurs;
    QAction *m_useTheirs;
    QAction *m_markResolved;
    QToolButton *m_continue;
};
