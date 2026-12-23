#pragma once

#include <QKeySequence>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QWidget>

#include <memory>

class MainWindow;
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

    /// Finds a visible widget in any of the application's windows by object name; null if there is none.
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

    /// The text of every row in one of the revision grid's columns, found by its heading.
    QStringList gridColumn(const QString &heading) const;
    /// The Message column.
    QStringList subjects() const;
    /// The Message column of the selected rows, top to bottom.
    QStringList selectedSubjects() const;
    /// Clicks the row with this subject, for example with Ctrl held down.
    void clickCommit(const QString &subject, Qt::KeyboardModifiers modifiers = {}) const;
    /// Right-clicks the row with this subject. The menu that opens is called "commitMenu".
    void openCommitMenu(const QString &subject) const;

private:
    void pressCommit(const QString &subject, Qt::MouseButton button, Qt::KeyboardModifiers modifiers) const;
    QWidget *findWidget(const QString &objectName) const;

    std::unique_ptr<MainWindow> m_window;
};
