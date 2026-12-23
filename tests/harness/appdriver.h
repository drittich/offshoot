#pragma once

#include <QKeySequence>
#include <QModelIndex>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QWidget>

class MainWindow;
class QAbstractItemView;
class QAction;

/**
 * Starts the application and uses it as a person would.
 *
 * Git runs in the background, so check results with QTRY_COMPARE or QTRY_VERIFY.
 */
class AppDriver
{
public:
    /// Starts the application with these command-line arguments. Within one test function, settings
    /// survive from one AppDriver to the next, so destroying one and creating another is a restart.
    explicit AppDriver(const QStringList &arguments = {});
    ~AppDriver();
    Q_DISABLE_COPY_MOVE(AppDriver)

    MainWindow *window() const;
    QString title() const;

    /// Finds a visible widget by object name in any of the application's windows, preferring the active one; null if there is none.
    template<typename T = QWidget>
    T *find(const QString &objectName) const
    {
        return qobject_cast<T *>(findWidget(objectName));
    }
    /// Whether a widget with this object name is visible.
    bool shows(const QString &objectName) const;

    /// Presses keys in the widget that has focus.
    void press(const QKeySequence &keys) const;
    /// Finds a menu bar item by its visible text, such as "Repository", "Refresh"; null if there is none.
    QAction *menuItem(const QString &menu, const QString &item) const;

    /// Opens a repository with Ctrl+O and the folder picker.
    void openWithPicker(const QString &path) const;

    /// The text of the message banner, or empty when it isn't shown.
    QString message() const;

    /// Everything in the open confirmation: the question, the consequences and each item of its lists after a bullet. Empty if there is none.
    QString confirmation() const;

    /// The text of every commit in one of the revision grid's columns, found by its heading.
    QStringList gridColumn(const QString &heading) const;
    /// The Message column.
    QStringList subjects() const;
    /// The Message column of the selected commits, top to bottom.
    QStringList selectedSubjects() const;
    /// The Message column of the rows for uncommitted work, such as "Commit index: 1 added". The functions about
    /// commits leave these rows out, except where they take a subject: that can be "Working directory" or "Commit index".
    QStringList workingRows() const;
    QStringList selectedWorkingRows() const;
    /// The Message cell of the row with this subject. Its row number also counts the rows for uncommitted work.
    QModelIndex commitIndex(const QString &subject) const;
    /// Clicks the row with this subject, for example with Ctrl held down.
    void clickCommit(const QString &subject, Qt::KeyboardModifiers modifiers = {}) const;
    /// Right-clicks the row with this subject. The menu that opens is called "commitMenu".
    void openCommitMenu(const QString &subject) const;

    /// Clicks the row of the left panel with this text. Its folder must be open.
    void clickRef(const QString &text) const;
    void doubleClickRef(const QString &text) const;
    /// Right-clicks that row. The menu that opens is called "refMenu".
    void openRefMenu(const QString &text) const;

    /// The entries of the open context menu with this object name that can be chosen, without accelerators.
    QStringList enabledEntries(const QString &menu) const;
    /// The entries of that menu that are greyed out.
    QStringList disabledEntries(const QString &menu) const;
    /// Chooses an entry of an open context menu, or opens the submenu it leads to.
    void choose(const QString &menu, const QString &entry) const;

private:
    /// Clicks the row and returns where.
    QPoint pressRef(const QString &text, Qt::MouseButton button) const;
    QStringList entries(const QString &menu, bool enabled) const;
    void pressCommit(const QString &subject, Qt::MouseButton button, Qt::KeyboardModifiers modifiers) const;
    /// The first row of the grid that is a commit.
    static int firstCommitRow(const QAbstractItemView *grid);
    QStringList messages(bool ofCommits, bool selectedOnly) const;
    QWidget *findWidget(const QString &objectName) const;

    QPointer<MainWindow> m_window;
};
