#pragma once

/// What the tests for staging, unstaging and discarding parts of a file share.

#include "harness/appdriver.h"
#include "harness/testrepository.h"

#include <QAbstractButton>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QTextBlock>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

inline const QString unstagedList = u"unstagedFiles"_s;
inline const QString stagedList = u"stagedFiles"_s;

inline QTreeWidget *tree(const AppDriver &app, const QString &list)
{
    const QWidget *panel = app.find(list);
    return panel ? panel->findChild<QTreeWidget *>(u"fileList"_s) : nullptr;
}

inline QStringList files(const AppDriver &app, const QString &list)
{
    QStringList rows;
    if (auto *view = tree(app, list)) {
        for (QTreeWidgetItemIterator it(view, QTreeWidgetItemIterator::NotHidden | QTreeWidgetItemIterator::Selectable); *it; ++it) {
            rows << (*it)->data(0, Qt::AccessibleTextRole).toString();
        }
    }
    return rows;
}

inline void clickFile(const AppDriver &app, const QString &list, const QString &name, Qt::KeyboardModifiers modifiers = {})
{
    auto *view = tree(app, list);
    QVERIFY(view);
    const QList<QTreeWidgetItem *> items = view->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
    QVERIFY2(!items.isEmpty(), qPrintable(u"The list has no file "_s + name));
    view->scrollToItem(items.first());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, modifiers, view->visualItemRect(items.first()).center());
}

/// The diff's hunks, without the lines above them.
inline QStringList hunks(const AppDriver &app)
{
    const auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    QStringList lines = view ? view->toPlainText().split(u'\n') : QStringList();
    while (!lines.isEmpty() && !lines.first().startsWith(u"@@"_s)) {
        lines.removeFirst();
    }
    while (!lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }
    return lines;
}

/// The added and removed lines shown.
inline QStringList changes(const AppDriver &app)
{
    QStringList lines = hunks(app);
    lines.removeIf([](const QString &line) {
        return !line.startsWith(u'+') && !line.startsWith(u'-');
    });
    return lines;
}

/// The same without lines that only gained or lost their newline.
inline QStringList changesOfText(const AppDriver &app)
{
    QStringList lines = changes(app);
    for (const QString &line : changes(app)) {
        if (const QString added = u'+' + line.sliced(1); line.startsWith(u'-') && lines.contains(added)) {
            lines.removeOne(line);
            lines.removeOne(added);
        }
    }
    return lines;
}

/// Opens the Commit window and shows one file's diff.
inline void showFile(const AppDriver &app, const QString &list, const QString &name)
{
    if (!app.shows(u"commitWindow"_s)) {
        QTRY_VERIFY(!app.workingRows().isEmpty());
        app.press(Qt::CTRL | Qt::Key_Space);
        QTRY_VERIFY(app.shows(u"commitWindow"_s));
        QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
    }
    QTRY_VERIFY(tree(app, list) && !tree(app, list)->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).isEmpty());
    clickFile(app, list, name);
    QTRY_COMPARE(app.find<QLabel>(u"diffTitle"_s)->text(), (list == stagedList ? u"Staged: "_s : u"Unstaged: "_s) + name.section(u" → "_s, -1));
    QTRY_VERIFY(!hunks(app).isEmpty());
}

/// Selects from the start of the first line with one text to the end of the next with another, which are both in a hunk.
/// Without a second text, only puts the cursor on the line.
inline void select(const AppDriver &app, const QString &from, const QString &to = {})
{
    app.press(Qt::CTRL | Qt::Key_2);
    auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    QVERIFY(view);
    QTextBlock block = view->document()->begin();
    while (block.isValid() && !block.text().startsWith(u"@@"_s)) {
        block = block.next();
    }
    while (block.isValid() && block.text() != from) {
        block = block.next();
    }
    QVERIFY2(block.isValid(), qPrintable(u"The diff has no line "_s + from));
    QTextCursor cursor(block);
    if (!to.isNull()) {
        while (block.isValid() && block.text() != to) {
            block = block.next();
        }
        QVERIFY2(block.isValid(), qPrintable(u"The diff has no line "_s + to));
        cursor.setPosition(block.position() + block.length() - 1, QTextCursor::KeepAnchor);
    }
    view->setTextCursor(cursor);
}

/// Exactly what git prints, where TestRepository::git() gives text.
inline QByteArray gitBytes(const TestRepository &repository, const QStringList &arguments)
{
    QProcess process;
    process.setWorkingDirectory(repository.path());
    process.start(u"git"_s, arguments);
    process.waitForFinished();
    return process.exitCode() == 0 ? process.readAllStandardOutput() : "error: " + process.readAllStandardError();
}

inline QByteArray inIndex(const TestRepository &repository, const QString &path)
{
    return gitBytes(repository, {u"cat-file"_s, u"blob"_s, u":"_s + path});
}

inline QByteArray onDisk(const TestRepository &repository, const QString &path)
{
    QFile file(repository.path(path));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("missing");
}

inline QString status(const TestRepository &repository)
{
    return repository.git({u"status"_s, u"--porcelain"_s, u"--untracked-files=all"_s});
}

/// The added and removed lines between two states, in alphabetical order.
inline QByteArrayList changedLines(const TestRepository &repository, const QStringList &comparison, const QString &path)
{
    QByteArrayList lines = gitBytes(repository, QStringList{u"diff"_s, u"-U0"_s} + comparison + QStringList{u"--"_s, path}).split('\n');
    lines.removeIf([](const QByteArray &line) {
        return (!line.startsWith('+') && !line.startsWith('-')) || line.startsWith("+++") || line.startsWith("---");
    });
    std::ranges::sort(lines);
    return lines;
}

inline QMessageBox *confirmation(const AppDriver &app)
{
    return app.find<QMessageBox>(u"confirmation"_s);
}

inline QString confirmationText(const AppDriver &app)
{
    const auto *box = confirmation(app);
    return box ? box->text() + u'\n' + box->informativeText() : QString();
}

/// Closes the window's dialog by one of its buttons or keys, and goes back to the Commit window.
inline void returnToCommitWindow(const AppDriver &app)
{
    QTRY_VERIFY(!app.shows(u"confirmation"_s) && !app.shows(u"failureDialog"_s));
    app.find(u"commitWindow"_s)->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
}

inline void confirm(const AppDriver &app)
{
    QTRY_VERIFY(confirmation(app));
    QCOMPARE(confirmation(app)->parentWidget(), app.find(u"commitWindow"_s));
    QTest::mouseClick(app.find<QPushButton>(u"confirmButton"_s), Qt::LeftButton);
    returnToCommitWindow(app);
}

/// Checks that an action was refused with this text, and closes the message.
inline void expectFailure(const AppDriver &app, const QString &text)
{
    QTRY_VERIFY(app.shows(u"failureOutput"_s));
    const QString output = app.find<QPlainTextEdit>(u"failureOutput"_s)->toPlainText();
    QVERIFY2(output.contains(text), qPrintable(output));
    app.press(Qt::Key_Escape);
    returnToCommitWindow(app);
}

/// Opens the diff's context menu with the mouse on the line with this text.
inline void openMenuOn(const AppDriver &app, const QString &text)
{
    auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    QTextBlock block = view->document()->begin();
    while (block.isValid() && block.text() != text) {
        block = block.next();
    }
    QVERIFY(block.isValid());
    const QTextCursor before = view->textCursor();
    view->setTextCursor(QTextCursor(block));
    const QPoint position = view->cursorRect().center() + QPoint(2, 0);
    view->setTextCursor(before);
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, view->viewport()->mapToGlobal(position));
    QApplication::sendEvent(view->viewport(), &event);
    QTRY_VERIFY(app.shows(u"viewerMenu"_s));
}

inline void closeMenu(const AppDriver &app)
{
    auto *menu = app.find<QMenu>(u"viewerMenu"_s);
    QVERIFY(menu);
    // Offscreen, the menu becomes the active window a moment later, and nothing makes the one below active again.
    QVERIFY(QTest::qWaitForWindowActive(menu));
    QTest::keyClick(menu, Qt::Key_Escape);
    app.find(u"commitWindow"_s)->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
}

inline const QStringList lineCommands{u"Stage Lines"_s, u"Unstage Lines"_s, u"Discard Lines…"_s, u"Stage Hunk"_s, u"Unstage Hunk"_s, u"Discard Hunk…"_s};

/// Which of the commands for lines and hunks the diff's context menu now offers.
inline QStringList offered(const AppDriver &app)
{
    auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    if (!view) {
        return {};
    }
    QContextMenuEvent event(QContextMenuEvent::Keyboard, {}, view->viewport()->mapToGlobal(QPoint()));
    QApplication::sendEvent(view->viewport(), &event);
    QStringList entries = app.enabledEntries(u"viewerMenu"_s);
    closeMenu(app);
    entries.removeIf([](const QString &entry) {
        return !lineCommands.contains(entry);
    });
    return entries;
}

/// Commits the old contents, and puts the new ones on disk or, to unstage from, in the index as well.
inline void setUp(TestRepository &repository, const QString &path, const QByteArray &before, const QByteArray &after, Qt::Key action)
{
    repository.write(path, before);
    repository.commit(u"First"_s);
    repository.write(path, after);
    if (action == Qt::Key_U) {
        repository.git({u"add"_s, u"--all"_s});
    }
}

/// Presses the key for the selected lines and agrees if the application asks.
inline void act(const AppDriver &app, Qt::Key action)
{
    app.press(action);
    if (action == Qt::Key_R) {
        confirm(app);
    }
}

/// What the action changes: the file on disk or in the index.
inline QByteArray result(const TestRepository &repository, const QString &path, Qt::Key action)
{
    return action == Qt::Key_R ? onDisk(repository, path) : inIndex(repository, path);
}

struct Line {
    QByteArray text;
    bool hasNewline = true;
};

inline QByteArray joined(const QList<Line> &lines)
{
    QByteArray bytes;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        // A line can only lack its newline at the end of the file.
        bytes += lines[i].text + (lines[i].hasNewline || i + 1 < lines.size() ? "\n" : "");
    }
    return bytes;
}
