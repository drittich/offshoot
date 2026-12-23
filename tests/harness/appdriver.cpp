#include "harness/appdriver.h"

#include "app/application.h"
#include "harness/environment.h"
#include "views/revisionmodel.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QFileDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QTreeView>

#include <csignal>

AppDriver::AppDriver(const QStringList &arguments)
{
    // Cancelling a read stops git with SIGTERM, which can arrive after the fork but before git itself
    // starts. Qt Test's crash handler would then run in that copy of the test, and can deadlock.
    std::signal(SIGTERM, SIG_DFL);

    prepareSettings();
    m_window = launchMainWindow(QStringList{QApplication::applicationFilePath()} + arguments);
    m_window->activateWindow();
    if (!QTest::qWaitForWindowActive(m_window)) {
        qFatal("The main window did not become active");
    }
}

AppDriver::~AppDriver()
{
    // Null if the test closed the window, which deletes it.
    delete m_window;
}

MainWindow *AppDriver::window() const
{
    return m_window;
}

QString AppDriver::title() const
{
    return m_window->windowTitle();
}

QWidget *AppDriver::findWidget(const QString &objectName) const
{
    QWidget *found = nullptr;
    const QWidgetList widgets = QApplication::allWidgets();
    for (QWidget *widget : widgets) {
        if (widget->objectName() == objectName && widget->isVisible() && (!found || widget->window() == QApplication::activeWindow())) {
            found = widget;
        }
    }
    return found;
}

QString AppDriver::confirmation() const
{
    const QWidget *dialog = findWidget(QStringLiteral("confirmation"));
    if (!dialog) {
        return {};
    }
    QStringList text;
    const QList<QLabel *> labels = dialog->findChildren<QLabel *>();
    for (const QLabel *label : labels) {
        text << label->text();
    }
    const QList<QListWidget *> lists = dialog->findChildren<QListWidget *>();
    for (const QListWidget *list : lists) {
        for (int row = 0; row < list->count(); ++row) {
            text << QStringLiteral("• ") + list->item(row)->text();
        }
    }
    text.removeAll(QString());
    return text.join(QLatin1Char('\n'));
}

bool AppDriver::shows(const QString &objectName) const
{
    return findWidget(objectName) != nullptr;
}

void AppDriver::press(const QKeySequence &keys) const
{
    if (QWidget *dialog = QApplication::activeModalWidget(); dialog && !QApplication::activePopupWidget()) {
        // A dialog that has just opened gets the focus a moment later.
        QTRY_COMPARE(QApplication::activeWindow(), dialog);
    } else if (!QApplication::activeWindow()) {
        // Offscreen there is no window manager to do this when a dialog closes.
        m_window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_window));
    }
    QWidget *target = QApplication::focusWidget();
    if (!target) {
        target = QApplication::activeWindow();
    }
    QTest::keySequence(target ? target : m_window, keys);
}

QAction *AppDriver::menuItem(const QString &menu, const QString &item) const
{
    const auto findIn = [](const QWidget *widget, const QString &text) -> QAction * {
        const QList<QAction *> actions = widget->actions();
        for (QAction *action : actions) {
            if (KLocalizedString::removeAcceleratorMarker(action->text()) == text) {
                return action;
            }
        }
        return nullptr;
    };
    const QAction *menuAction = findIn(m_window->menuBar(), menu);
    return menuAction ? findIn(menuAction->menu(), item) : nullptr;
}

void AppDriver::openWithPicker(const QString &path) const
{
    press(Qt::CTRL | Qt::Key_O);
    auto *dialog = find<QFileDialog>(QStringLiteral("openRepositoryDialog"));
    QVERIFY2(dialog, "The folder picker did not open");
    auto *edit = dialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
    QVERIFY(edit);
    edit->setText(path);
    QTest::keyClick(edit, Qt::Key_Return);
    QVERIFY2(!dialog->isVisible(), "The folder picker did not accept the path");
}

QString AppDriver::message() const
{
    const auto *banner = find<KMessageWidget>(QStringLiteral("messageBanner"));
    return banner ? banner->text() : QString();
}

int AppDriver::firstCommitRow(const QAbstractItemView *grid)
{
    int row = 0;
    while (row < grid->model()->rowCount() && grid->model()->index(row, 0).data(RevisionModel::RevisionRole).value<Revision>().isUncommitted()) {
        ++row;
    }
    return row;
}

QStringList AppDriver::gridColumn(const QString &heading) const
{
    const auto *grid = find<QAbstractItemView>(QStringLiteral("revisionGrid"));
    if (!grid) {
        return {};
    }
    const QAbstractItemModel *model = grid->model();
    for (int column = 0; column < model->columnCount(); ++column) {
        if (model->headerData(column, Qt::Horizontal).toString() == heading) {
            QStringList texts;
            for (int row = firstCommitRow(grid); row < model->rowCount(); ++row) {
                texts << model->index(row, column).data().toString();
            }
            return texts;
        }
    }
    qFatal("The revision grid has no column called %s", qPrintable(heading));
}

QStringList AppDriver::subjects() const
{
    return gridColumn(QStringLiteral("Message"));
}

QStringList AppDriver::messages(bool ofCommits, bool selectedOnly) const
{
    const auto *grid = find<QAbstractItemView>(QStringLiteral("revisionGrid"));
    if (!grid) {
        return {};
    }
    const int firstCommit = firstCommitRow(grid);
    const int end = ofCommits ? grid->model()->rowCount() : firstCommit;
    QStringList texts;
    for (int row = ofCommits ? firstCommit : 0; row < end; ++row) {
        if (!selectedOnly || grid->selectionModel()->isRowSelected(row)) {
            texts << grid->model()->index(row, RevisionModel::MessageColumn).data().toString();
        }
    }
    return texts;
}

QStringList AppDriver::selectedSubjects() const
{
    return messages(true, true);
}

QStringList AppDriver::workingRows() const
{
    return messages(false, false);
}

QStringList AppDriver::selectedWorkingRows() const
{
    return messages(false, true);
}

QModelIndex AppDriver::commitIndex(const QString &subject) const
{
    const auto *grid = find<QAbstractItemView>(QStringLiteral("revisionGrid"));
    if (!grid) {
        return {};
    }
    const int firstCommit = firstCommitRow(grid);
    for (int row = 0; row < grid->model()->rowCount(); ++row) {
        const QModelIndex index = grid->model()->index(row, RevisionModel::MessageColumn);
        const QString text = index.data().toString();
        // The changes are counted after the name.
        if (text == subject || (row < firstCommit && text.startsWith(subject + QLatin1Char(':')))) {
            return index;
        }
    }
    return {};
}

void AppDriver::clickCommit(const QString &subject, Qt::KeyboardModifiers modifiers) const
{
    pressCommit(subject, Qt::LeftButton, modifiers);
}

void AppDriver::openCommitMenu(const QString &subject) const
{
    pressCommit(subject, Qt::RightButton, {});
}

void AppDriver::pressCommit(const QString &subject, Qt::MouseButton button, Qt::KeyboardModifiers modifiers) const
{
    auto *grid = find<QAbstractItemView>(QStringLiteral("revisionGrid"));
    QVERIFY(grid);
    const QModelIndex index = commitIndex(subject);
    QVERIFY2(index.isValid(), qPrintable(QStringLiteral("No commit has the subject ") + subject));
    grid->scrollTo(index);
    const QPoint position = grid->visualRect(index).center();
    QTest::mouseClick(grid->viewport(), button, modifiers, position);
    if (button == Qt::RightButton) {
        // QTest sends only the press and release; the platform normally adds this.
        QContextMenuEvent event(QContextMenuEvent::Mouse, position, grid->viewport()->mapToGlobal(position));
        QApplication::sendEvent(grid->viewport(), &event);
    }
}

void AppDriver::clickRef(const QString &text) const
{
    pressRef(text, Qt::LeftButton);
}

void AppDriver::doubleClickRef(const QString &text) const
{
    const QPoint position = pressRef(text, Qt::LeftButton);
    QTest::mouseDClick(find<QTreeView>(QStringLiteral("refsTree"))->viewport(), Qt::LeftButton, {}, position);
}

void AppDriver::openRefMenu(const QString &text) const
{
    const QPoint position = pressRef(text, Qt::RightButton);
    QWidget *viewport = find<QTreeView>(QStringLiteral("refsTree"))->viewport();
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, viewport->mapToGlobal(position));
    QApplication::sendEvent(viewport, &event);
}

QPoint AppDriver::pressRef(const QString &text, Qt::MouseButton button) const
{
    auto *tree = find<QTreeView>(QStringLiteral("refsTree"));
    if (!tree) {
        qFatal("The left panel isn't shown");
    }
    QModelIndex row = tree->model()->index(0, 0);
    while (row.isValid() && row.data().toString() != text) {
        row = tree->indexBelow(row);
    }
    if (!row.isValid()) {
        qFatal("The left panel doesn't show %s", qPrintable(text));
    }
    tree->scrollTo(row);
    const QPoint position = tree->visualRect(row).center();
    QTest::mouseClick(tree->viewport(), button, {}, position);
    return position;
}

QStringList AppDriver::entries(const QString &menu, bool enabled) const
{
    QStringList texts;
    if (const auto *open = find<QMenu>(menu)) {
        const QList<QAction *> actions = open->actions();
        for (const QAction *action : actions) {
            if (!action->isSeparator() && action->isVisible() && action->isEnabled() == enabled) {
                texts << KLocalizedString::removeAcceleratorMarker(action->text());
            }
        }
    }
    return texts;
}

QStringList AppDriver::enabledEntries(const QString &menu) const
{
    return entries(menu, true);
}

QStringList AppDriver::disabledEntries(const QString &menu) const
{
    return entries(menu, false);
}

void AppDriver::choose(const QString &menu, const QString &entry) const
{
    auto *open = find<QMenu>(menu);
    QVERIFY2(open, qPrintable(QStringLiteral("This menu isn't open: ") + menu));
    const QList<QAction *> actions = open->actions();
    for (QAction *action : actions) {
        if (KLocalizedString::removeAcceleratorMarker(action->text()) == entry) {
            open->setActiveAction(action);
            QTest::keyClick(open, action->menu() ? Qt::Key_Right : Qt::Key_Return);
            return;
        }
    }
    QFAIL(qPrintable(QStringLiteral("The menu has no entry ") + entry));
}
