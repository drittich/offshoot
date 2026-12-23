#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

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

namespace
{
const QString unstagedList = u"unstagedFiles"_s;
const QString stagedList = u"stagedFiles"_s;

QTreeWidget *tree(const AppDriver &app, const QString &list)
{
    const QWidget *panel = app.find(list);
    return panel ? panel->findChild<QTreeWidget *>(u"fileList"_s) : nullptr;
}

QStringList files(const AppDriver &app, const QString &list)
{
    QStringList rows;
    if (auto *view = tree(app, list)) {
        for (QTreeWidgetItemIterator it(view, QTreeWidgetItemIterator::NotHidden | QTreeWidgetItemIterator::Selectable); *it; ++it) {
            rows << (*it)->data(0, Qt::AccessibleTextRole).toString();
        }
    }
    return rows;
}

void clickFile(const AppDriver &app, const QString &list, const QString &name, Qt::KeyboardModifiers modifiers = {})
{
    auto *view = tree(app, list);
    QVERIFY(view);
    const QList<QTreeWidgetItem *> items = view->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
    QVERIFY2(!items.isEmpty(), qPrintable(u"The list has no file "_s + name));
    view->scrollToItem(items.first());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, modifiers, view->visualItemRect(items.first()).center());
}

/// The diff's hunks, without the lines above them.
QStringList hunks(const AppDriver &app)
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
QStringList changes(const AppDriver &app)
{
    QStringList lines = hunks(app);
    lines.removeIf([](const QString &line) {
        return !line.startsWith(u'+') && !line.startsWith(u'-');
    });
    return lines;
}

/// The same without lines that only gained or lost their newline.
QStringList changesOfText(const AppDriver &app)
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
void showFile(const AppDriver &app, const QString &list, const QString &name)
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
void select(const AppDriver &app, const QString &from, const QString &to = {})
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
QByteArray gitBytes(const TestRepository &repository, const QStringList &arguments)
{
    QProcess process;
    process.setWorkingDirectory(repository.path());
    process.start(u"git"_s, arguments);
    process.waitForFinished();
    return process.exitCode() == 0 ? process.readAllStandardOutput() : "error: " + process.readAllStandardError();
}

QByteArray inIndex(const TestRepository &repository, const QString &path)
{
    return gitBytes(repository, {u"cat-file"_s, u"blob"_s, u":"_s + path});
}

QByteArray onDisk(const TestRepository &repository, const QString &path)
{
    QFile file(repository.path(path));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("missing");
}

QString status(const TestRepository &repository)
{
    return repository.git({u"status"_s, u"--porcelain"_s, u"--untracked-files=all"_s});
}

/// The added and removed lines between two states, in alphabetical order.
QByteArrayList changedLines(const TestRepository &repository, const QStringList &comparison, const QString &path)
{
    QByteArrayList lines = gitBytes(repository, QStringList{u"diff"_s, u"-U0"_s} + comparison + QStringList{u"--"_s, path}).split('\n');
    lines.removeIf([](const QByteArray &line) {
        return (!line.startsWith('+') && !line.startsWith('-')) || line.startsWith("+++") || line.startsWith("---");
    });
    std::ranges::sort(lines);
    return lines;
}

QMessageBox *confirmation(const AppDriver &app)
{
    return app.find<QMessageBox>(u"confirmation"_s);
}

QString confirmationText(const AppDriver &app)
{
    const auto *box = confirmation(app);
    return box ? box->text() + u'\n' + box->informativeText() : QString();
}

/// Closes the window's dialog by one of its buttons or keys, and goes back to the Commit window.
void returnToCommitWindow(const AppDriver &app)
{
    QTRY_VERIFY(!app.shows(u"confirmation"_s) && !app.shows(u"failureDialog"_s));
    app.find(u"commitWindow"_s)->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
}

void confirm(const AppDriver &app)
{
    QTRY_VERIFY(confirmation(app));
    QCOMPARE(confirmation(app)->parentWidget(), app.find(u"commitWindow"_s));
    QTest::mouseClick(app.find<QPushButton>(u"confirmButton"_s), Qt::LeftButton);
    returnToCommitWindow(app);
}

/// Checks that an action was refused with this text, and closes the message.
void expectFailure(const AppDriver &app, const QString &text)
{
    QTRY_VERIFY(app.shows(u"failureOutput"_s));
    const QString output = app.find<QPlainTextEdit>(u"failureOutput"_s)->toPlainText();
    QVERIFY2(output.contains(text), qPrintable(output));
    app.press(Qt::Key_Escape);
    returnToCommitWindow(app);
}

/// Opens the diff's context menu with the mouse on the line with this text.
void openMenuOn(const AppDriver &app, const QString &text)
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

void closeMenu(const AppDriver &app)
{
    auto *menu = app.find<QMenu>(u"viewerMenu"_s);
    QVERIFY(menu);
    // Offscreen, the menu becomes the active window a moment later, and nothing makes the one below active again.
    QVERIFY(QTest::qWaitForWindowActive(menu));
    QTest::keyClick(menu, Qt::Key_Escape);
    app.find(u"commitWindow"_s)->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
}

const QStringList lineCommands{u"Stage Lines"_s, u"Unstage Lines"_s, u"Discard Lines…"_s, u"Stage Hunk"_s, u"Unstage Hunk"_s, u"Discard Hunk…"_s};

/// Which of the commands for lines and hunks the diff's context menu now offers.
QStringList offered(const AppDriver &app)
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
void setUp(TestRepository &repository, const QString &path, const QByteArray &before, const QByteArray &after, Qt::Key action)
{
    repository.write(path, before);
    repository.commit(u"First"_s);
    repository.write(path, after);
    if (action == Qt::Key_U) {
        repository.git({u"add"_s, u"--all"_s});
    }
}

/// Presses the key for the selected lines and agrees if the application asks.
void act(const AppDriver &app, Qt::Key action)
{
    app.press(action);
    if (action == Qt::Key_R) {
        confirm(app);
    }
}

/// What the action changes: the file on disk or in the index.
QByteArray result(const TestRepository &repository, const QString &path, Qt::Key action)
{
    return action == Qt::Key_R ? onDisk(repository, path) : inIndex(repository, path);
}

struct Line {
    QByteArray text;
    bool hasNewline = true;
};

QByteArray joined(const QList<Line> &lines)
{
    QByteArray bytes;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        // A line can only lack its newline at the end of the file.
        bytes += lines[i].text + (lines[i].hasNewline || i + 1 < lines.size() ? "\n" : "");
    }
    return bytes;
}
}

class TestPartialStaging : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void stagesSelectedLines();
    void everySubsetOfAHunk_data();
    void everySubsetOfAHunk();
    void endOfFileAndBytes_data();
    void endOfFileAndBytes();
    void hunkAtTheCursor();
    void selectionCountsLinesWithSelectedText();
    void newFiles();
    void unstagesPartOfANewFile();
    void discardsPartOfANewFile();
    void deletedFiles();
    void unstagesAndDiscardsPartOfADeletedFile();
    void renameAndModeStayStaged();
    void refusesWhenTheFileChanged();
    void refusesDiscardWhenTheFileChangedWhileAsking();
    void secondKeyPressWaitsForTheNewDiff();
    void unavailableWhileWhitespaceIsIgnored();
    void worksWithAnyAmountOfContext();
    void refusesWhenLinesMatchDifferently();
    void userSettingsDoNotMatter();
    void unusualNames_data();
    void unusualNames();
    void offersOnlyWhatApplies();
    void lettersAreTypedInTheSearchField();
    void discardNamesWhatIsLost();
    void discardsFiles();
    void discardingFilesNeedsConsent();
    void discardRefusesChangedFiles();
    void discardNeverDeletesWhatIsInTheWay();
};

void TestPartialStaging::stagesSelectedLines()
{
    TestRepository repository;
    repository.write(u"file"_s, "one\ntwo\nthree\n");
    repository.commit(u"First"_s);
    repository.write(u"file"_s, "one\nTWO\nthree\nfour\nfive\n");
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);

    select(app, u"+four"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "one\ntwo\nthree\nfour\n");
    QCOMPARE(onDisk(repository, u"file"_s), "one\nTWO\nthree\nfour\nfive\n");
    // Only the rest is still to be staged, and the reader keeps their place.
    QTRY_COMPARE(changes(app), QStringList({u"-two"_s, u"+TWO"_s, u"+five"_s}));
    QCOMPARE(files(app, stagedList), QStringList{u"file, modified"_s});

    select(app, u"-two"_s, u"+TWO"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "one\nTWO\nthree\nfour\n");
}

void TestPartialStaging::everySubsetOfAHunk_data()
{
    QTest::addColumn<Qt::Key>("action");
    QTest::addColumn<QByteArray>("lineEnd");
    QTest::addColumn<bool>("oldHasNewline");
    QTest::addColumn<bool>("newHasNewline");
    for (const auto &[name, action] : {std::pair("stage", Qt::Key_S), std::pair("unstage", Qt::Key_U), std::pair("discard", Qt::Key_R)}) {
        QTest::addRow("%s", name) << action << QByteArray() << true << true;
        QTest::addRow("%s, CRLF", name) << action << QByteArray("\r") << true << true;
        QTest::addRow("%s, no newline before", name) << action << QByteArray() << false << true;
        QTest::addRow("%s, no newline after", name) << action << QByteArray() << true << false;
    }
}

void TestPartialStaging::everySubsetOfAHunk()
{
    QFETCH(const Qt::Key, action);
    QFETCH(const QByteArray, lineEnd);
    QFETCH(const bool, oldHasNewline);
    QFETCH(const bool, newHasNewline);
    struct Change {
        char sign;
        Line line;
    };
    // As Git shows it: one hunk with four changed lines.
    const QList<Change> diff{{' ', {"a" + lineEnd}},
                             {'-', {"b" + lineEnd}},
                             {'+', {"B" + lineEnd}},
                             {' ', {"c" + lineEnd}},
                             {'-', {"d" + lineEnd, oldHasNewline}},
                             {'+', {"D" + lineEnd, newHasNewline}}};
    const QList<int> changed{1, 2, 4, 5};
    constexpr unsigned subsets = 1U << 4;

    // One file for each subset.
    const auto contents = [&diff](char leftOut) {
        QList<Line> lines;
        for (const Change &change : diff) {
            if (change.sign != leftOut) {
                lines << change.line;
            }
        }
        return joined(lines);
    };
    TestRepository repository;
    for (unsigned subset = 1; subset < subsets; ++subset) {
        repository.write(QString::number(subset + 10), contents('+'));
    }
    repository.commit(u"First"_s);
    for (unsigned subset = 1; subset < subsets; ++subset) {
        repository.write(QString::number(subset + 10), contents('-'));
    }
    if (action == Qt::Key_U) {
        repository.git({u"add"_s, u"--all"_s});
    }
    AppDriver app({repository.path()});

    for (unsigned subset = 1; subset < subsets; ++subset) {
        const QString name = QString::number(subset + 10);
        showFile(app, action == Qt::Key_U ? stagedList : unstagedList, name);
        const auto isSelected = [&](int position) { return (subset >> changed.indexOf(position)) & 1U; };
        const auto text = [&](int position) { return QChar::fromLatin1(diff[position].sign) + QString::fromLatin1(diff[position].line.text).trimmed(); };
        QStringList left;
        for (const int position : changed) {
            left << text(position);
        }
        QTRY_COMPARE(changes(app), left);
        for (int position = 0; position < diff.size(); ++position) {
            if (!changed.contains(position) || !isSelected(position)) {
                continue;
            }
            // Neighbouring lines are selected together, others one after another.
            const int first = position;
            while (changed.contains(position + 1) && isSelected(position + 1)) {
                ++position;
            }
            select(app, text(first), text(position));
            act(app, action);
            for (int done = first; done <= position; ++done) {
                left.removeOne(text(done));
            }
            if (left.isEmpty()) {
                QTRY_VERIFY(!files(app, action == Qt::Key_U ? stagedList : unstagedList).contains(name + u", modified"_s));
            } else {
                QTRY_COMPARE(changesOfText(app), left);
            }
        }

        // An action moves the file from one side of the comparison to the other, line by line.
        QList<Line> expected;
        for (int position = 0; position < diff.size(); ++position) {
            const char sign = diff[position].sign;
            const bool isAfter = (action == Qt::Key_S) == bool(changed.contains(position) && isSelected(position));
            if (sign == ' ' || (sign == '+') == isAfter) {
                expected << diff[position].line;
            }
        }
        QCOMPARE(result(repository, name, action), joined(expected));

        if (oldHasNewline && newHasNewline) {
            // Git agrees about which changes are on which side.
            QByteArrayList chosen;
            QByteArrayList others;
            for (const int position : changed) {
                (isSelected(position) ? chosen : others) << diff[position].sign + diff[position].line.text;
            }
            std::ranges::sort(chosen);
            std::ranges::sort(others);
            const QByteArrayList stagedLines = changedLines(repository, {u"--cached"_s}, name);
            const QByteArrayList unstagedLines = changedLines(repository, {}, name);
            QCOMPARE(stagedLines, action == Qt::Key_S ? chosen : action == Qt::Key_U ? others : QByteArrayList());
            QCOMPARE(unstagedLines, action == Qt::Key_S || action == Qt::Key_R ? others : chosen);
        }
    }
}

void TestPartialStaging::endOfFileAndBytes_data()
{
    QTest::addColumn<Qt::Key>("action");
    QTest::addColumn<QByteArray>("before");
    QTest::addColumn<QByteArray>("after");
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");
    QTest::addColumn<QByteArray>("expected");
    const auto add = [](const char *name, Qt::Key action, const QByteArray &before, const QByteArray &after, const QString &from, const QString &to, const QByteArray &expected) {
        QTest::newRow(name) << action << before << after << from << to << expected;
    };
    add("stage a line after one without newline", Qt::Key_S, "a\nb", "a\nb\nc\nd\n", u"+c"_s, {}, "a\nb\nc\n");
    add("stage a line before one that gains a newline", Qt::Key_S, "b", "new\nb\nc\n", u"+new"_s, {}, "new\nb");
    add("stage only the newline", Qt::Key_S, "a\nb", "a\nb\n", u"-b"_s, u"+b"_s, "a\nb\n");
    add("stage only the lack of a newline", Qt::Key_S, "a\nb\n", "a\nb", u"-b"_s, u"+b"_s, "a\nb");
    add("stage a last line without newline", Qt::Key_S, "a\n", "a\nb\nc", u"+c"_s, {}, "a\nc");
    add("stage all but a last line without newline", Qt::Key_S, "a\n", "a\nb\nc", u"+b"_s, {}, "a\nb\n");
    add("stage a removal before a lost newline", Qt::Key_S, "a\nb\nc\n", "a\nb", u"-c"_s, {}, "a\nb\n");
    add("stage a CRLF line after one without newline", Qt::Key_S, "a\r\nb", "a\r\nb\r\nc\r\n", u"+c"_s, {}, "a\r\nb\r\nc\r\n");
    add("stage from CRLF to LF", Qt::Key_S, "a\r\nb\r\n", "a\nb\n", u"-a␍"_s, u"-b␍"_s, "");
    add("unstage a removal after a line that lost its newline", Qt::Key_U, "a\nb\nc\n", "a\nb", u"-c"_s, {}, "a\nb\nc\n");
    add("discard a removal after a line that lost its newline", Qt::Key_R, "a\nb\nc\n", "a\nb", u"-c"_s, {}, "a\nb\nc\n");
    add("unstage an added line after one without newline", Qt::Key_U, "a\nb", "a\nb\nc\n", u"+c"_s, {}, "a\nb\n");
    add("discard an added line after one without newline", Qt::Key_R, "a\nb", "a\nb\nc\n", u"+c"_s, {}, "a\nb\n");
    add("discard all changes at the end", Qt::Key_R, "a\nb", "a\nb\nc\n", u"-b"_s, u"+c"_s, "a\nb");
    add("discard a removed CRLF line at the end", Qt::Key_R, "a\r\nb\r\nc\r\n", "a\r\nb", u"-c"_s, {}, "a\r\nb\r\nc\r\n");
    add("mixed line endings", Qt::Key_S, "a\nb\r\nc\n", "a\nx\r\ny\nb\r\nc\n", u"+x␍"_s, {}, "a\nx\r\nb\r\nc\n");
    add("invalid UTF-8", Qt::Key_S, "caf\xe9\n1\n", "caf\xe9\ncr\xe8me\n1\n2\n", u"+cr�me"_s, {}, "caf\xe9\ncr\xe8me\n1\n");
    add("invalid UTF-8 beside the change", Qt::Key_R, "caf\xe9\n1\n", "caf\xe9\ncr\xe8me\n1\n2\n", u"+2"_s, {}, "caf\xe9\ncr\xe8me\n1\n");
    add("control characters", Qt::Key_S, "1\n", "1\na\x01\x0c\x1b\n2\n", u"+a␁␌␛"_s, {}, "1\na\x01\x0c\x1b\n");
    add("lines that look like a patch", Qt::Key_S, "-- a\n", "@@ -1 +1 @@\n++ b\n\\ No newline at end of file\n-- a\nz\n", u"+++ b"_s, u"+\\ No newline at end of file"_s,
        "++ b\n\\ No newline at end of file\n-- a\n");
    add("trailing spaces and blank lines", Qt::Key_S, "\n\na\n", "\n \n\n\t \na  \n", u"-a"_s, u"+a  "_s, "\n\n\t \na  \n");
    add("emptied file", Qt::Key_S, "a\nb\n", "", u"-a"_s, u"-b"_s, "");
    add("fill an empty file", Qt::Key_S, "", "a\nb\n", u"+b"_s, {}, "b\n");
    add("unstage all of a filled file", Qt::Key_U, "", "a\nb\n", u"+a"_s, u"+b"_s, "");
    add("repeated lines", Qt::Key_S, "x\nx\nx\nx\nx\nx\nx\nx\nx\nx\n", "x\nx\nx\nx\nx\nx\ny\nx\nx\nx\nx\nz\n", u"+y"_s, {}, "x\nx\nx\nx\nx\nx\ny\nx\nx\nx\nx\n");
}

void TestPartialStaging::endOfFileAndBytes()
{
    QFETCH(const Qt::Key, action);
    QFETCH(const QByteArray, before);
    QFETCH(const QByteArray, after);
    QFETCH(const QString, from);
    QFETCH(const QString, to);
    QFETCH(const QByteArray, expected);
    TestRepository repository;
    setUp(repository, u"file"_s, before, after, action);
    AppDriver app({repository.path()});
    showFile(app, action == Qt::Key_U ? stagedList : unstagedList, u"file"_s);

    select(app, from, to);
    act(app, action);
    QTRY_COMPARE(result(repository, u"file"_s, action), expected);
    if (action != Qt::Key_R) {
        QCOMPARE(onDisk(repository, u"file"_s), after);
    }
}

void TestPartialStaging::hunkAtTheCursor()
{
    TestRepository repository;
    const QByteArray before = "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n";
    const QByteArray after = "one\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\nfourteen\nfifteen\n";
    const QByteArray onlySecond = "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\nfourteen\nfifteen\n";
    setUp(repository, u"file"_s, before, after, Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);

    // On a line that didn't change. Only the lines of a selection could be staged there, not this one.
    select(app, u" 12"_s);
    QCOMPARE(offered(app), QStringList({u"Stage Hunk"_s, u"Discard Hunk…"_s}));
    app.press(Qt::Key_S);
    app.press(Qt::SHIFT | Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), onlySecond);
    QTRY_COMPARE(changes(app), QStringList({u"-1"_s, u"+one"_s}));

    showFile(app, stagedList, u"file"_s);
    QTRY_COMPARE(changes(app).size(), 3);
    select(app, u"+fifteen"_s);
    app.press(Qt::SHIFT | Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"file"_s), before);
    QCOMPARE(onDisk(repository, u"file"_s), after);

    showFile(app, unstagedList, u"file"_s);
    QTRY_COMPARE(changes(app).size(), 5);
    select(app, u"-1"_s);
    app.press(Qt::SHIFT | Qt::Key_R);
    QTRY_VERIFY(confirmationText(app).contains(u"Discard 2 changed lines in “file”?"_s));
    confirm(app);
    QTRY_COMPARE(onDisk(repository, u"file"_s), onlySecond);
    QCOMPARE(inIndex(repository, u"file"_s), before);
}

void TestPartialStaging::selectionCountsLinesWithSelectedText()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "0\n", "0\na\nb\nc\nd\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);

    // This selects one line, and leaves the cursor at the start of the next.
    select(app, u"+b"_s);
    app.press(Qt::SHIFT | Qt::Key_Down);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "0\nb\n");

    // Part of a line stands for all of it.
    QTRY_COMPARE(changes(app), QStringList({u"+a"_s, u"+c"_s, u"+d"_s}));
    select(app, u"+c"_s);
    app.press(Qt::Key_Right);
    app.press(Qt::SHIFT | Qt::Key_Down);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "0\nb\nc\nd\n");
}

void TestPartialStaging::newFiles()
{
    TestRepository repository;
    repository.commit(u"First"_s);
    const QStringList names{u"part"_s, u"whole"_s, u"intended"_s};
    for (const QString &name : names) {
        repository.write(name, "a\nb\nc");
        QFile::setPermissions(repository.path(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    repository.git({u"add"_s, u"--intent-to-add"_s, u"intended"_s});
    AppDriver app({repository.path()});

    showFile(app, unstagedList, u"part"_s);
    select(app, u"+b"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"part"_s), "b\n");
    QTRY_COMPARE(changes(app), QStringList({u"+a"_s, u"+c"_s}));
    select(app, u"+c"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"part"_s), "b\nc");

    showFile(app, unstagedList, u"whole"_s);
    select(app, u"+a"_s);
    app.press(Qt::SHIFT | Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"whole"_s), "a\nb\nc");

    showFile(app, unstagedList, u"intended"_s);
    select(app, u"+a"_s, u"+b"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"intended"_s), "a\nb\n");
    QCOMPARE(status(repository), u"AM intended\nAM part\nA  whole"_s);
    QCOMPARE(repository.git({u"ls-files"_s, u"--stage"_s, u"intended"_s, u"part"_s, u"whole"_s}).count(u"100755"_s), 3);
}

void TestPartialStaging::unstagesPartOfANewFile()
{
    TestRepository repository;
    repository.commit(u"First"_s);
    repository.write(u"new"_s, "a\nb\nc\n");
    repository.git({u"add"_s, u"new"_s});
    AppDriver app({repository.path()});
    showFile(app, stagedList, u"new"_s);

    select(app, u"+b"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"new"_s), "a\nc\n");
    QTRY_COMPARE(changes(app), QStringList({u"+a"_s, u"+c"_s}));
    select(app, u"+a"_s, u"+c"_s);
    app.press(Qt::Key_U);
    // Without any of its lines, it isn't a new file any more, rather than an empty one.
    QTRY_COMPARE(status(repository), u"?? new"_s);
    QCOMPARE(onDisk(repository, u"new"_s), "a\nb\nc\n");
}

void TestPartialStaging::discardsPartOfANewFile()
{
    TestRepository repository;
    repository.commit(u"First"_s);
    repository.write(u"folder/new"_s, "a\nb\nc\n");
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"folder/new"_s);

    select(app, u"+b"_s);
    app.press(Qt::Key_R);
    QTRY_VERIFY(confirmation(app));
    QVERIFY(!confirmationText(app).contains(u"the file will be deleted"_s));
    confirm(app);
    QTRY_COMPARE(onDisk(repository, u"folder/new"_s), "a\nc\n");
    QTRY_COMPARE(changes(app), QStringList({u"+a"_s, u"+c"_s}));

    select(app, u"+a"_s, u"+c"_s);
    app.press(Qt::Key_R);
    QTRY_VERIFY(confirmationText(app).contains(u"the file will be deleted"_s));
    confirm(app);
    QTRY_COMPARE(status(repository), QString());
    QCOMPARE(onDisk(repository, u"folder/new"_s), "missing");
}

void TestPartialStaging::deletedFiles()
{
    TestRepository repository;
    repository.write(u"part"_s, "a\nb\nc");
    repository.write(u"whole"_s, "a\nb\nc");
    repository.commit(u"First"_s);
    QFile::remove(repository.path(u"part"_s));
    QFile::remove(repository.path(u"whole"_s));
    AppDriver app({repository.path()});

    showFile(app, unstagedList, u"part"_s);
    select(app, u"-b"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"part"_s), "a\nc");
    QCOMPARE(status(repository), u"MD part\n D whole"_s);

    showFile(app, unstagedList, u"whole"_s);
    select(app, u"-a"_s, u"-c"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(status(repository), u"MD part\nD  whole"_s);
}

void TestPartialStaging::unstagesAndDiscardsPartOfADeletedFile()
{
    TestRepository repository;
    const QStringList names{u"staged"_s, u"staged whole"_s, u"unstaged"_s, u"unstaged whole"_s};
    for (const QString &name : names) {
        repository.write(name, "a\nb\nc");
        QFile::setPermissions(repository.path(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    repository.commit(u"First"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"staged"_s, u"staged whole"_s});
    QFile::remove(repository.path(u"unstaged"_s));
    QFile::remove(repository.path(u"unstaged whole"_s));
    AppDriver app({repository.path()});

    showFile(app, stagedList, u"staged"_s);
    select(app, u"-b"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"staged"_s), "b\n");
    showFile(app, stagedList, u"staged whole"_s);
    select(app, u"-b"_s);
    app.press(Qt::SHIFT | Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"staged whole"_s), "a\nb\nc");
    QCOMPARE(repository.git({u"ls-files"_s, u"--stage"_s, u"staged"_s, u"staged whole"_s}).count(u"100755"_s), 2);

    showFile(app, unstagedList, u"unstaged"_s);
    select(app, u"-c"_s);
    act(app, Qt::Key_R);
    QTRY_COMPARE(onDisk(repository, u"unstaged"_s), "c");
    showFile(app, unstagedList, u"unstaged whole"_s);
    select(app, u"-a"_s, u"-c"_s);
    act(app, Qt::Key_R);
    QTRY_COMPARE(onDisk(repository, u"unstaged whole"_s), "a\nb\nc");
    QCOMPARE(status(repository), u"MD staged\n D \"staged whole\"\n M unstaged"_s);
}

void TestPartialStaging::renameAndModeStayStaged()
{
    TestRepository repository;
    repository.write(u"old"_s, "1\n2\n3\n4\n5\n6\n7\n8\n9\n");
    repository.commit(u"First"_s);
    repository.git({u"mv"_s, u"old"_s, u"new"_s});
    repository.write(u"new"_s, "1\n2\n3\n4\n5\n6\n7\n8\nnine\n");
    QFile::setPermissions(repository.path(u"new"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    repository.git({u"add"_s, u"new"_s});
    AppDriver app({repository.path()});
    showFile(app, stagedList, u"old → new"_s);

    select(app, u"-9"_s, u"+nine"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"new"_s), "1\n2\n3\n4\n5\n6\n7\n8\n9\n");
    QCOMPARE(status(repository), u"RM old -> new"_s);
    QVERIFY(repository.git({u"ls-files"_s, u"--stage"_s, u"new"_s}).startsWith(u"100755"_s));

    // Nor does staging lines stage a new mode.
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s});
    repository.write(u"old"_s, "1\n2\n3\n4\n5\n6\n7\n8\nnine\n");
    QFile::setPermissions(repository.path(u"old"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    app.press(Qt::Key_F5);
    showFile(app, unstagedList, u"old"_s);
    select(app, u"-9"_s, u"+nine"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"old"_s), "1\n2\n3\n4\n5\n6\n7\n8\nnine\n");
    QVERIFY(repository.git({u"ls-files"_s, u"--stage"_s, u"old"_s}).startsWith(u"100644"_s));
}

void TestPartialStaging::refusesWhenTheFileChanged()
{
    // The same block twice, so that an outdated patch would still find a place, but the wrong one.
    const QByteArray block = "{\nx\ny\nz\n}\n";
    const QByteArray changed = "{\nx\nY\nz\n}\n";
    TestRepository repository;
    setUp(repository, u"file"_s, block + block, block + changed, Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"-y"_s, u"+Y"_s);

    // On disk.
    repository.write(u"file"_s, "new\n" + changed + block);
    app.press(Qt::Key_S);
    expectFailure(app, u"has changed since its diff was shown"_s);
    QCOMPARE(inIndex(repository, u"file"_s), block + block);
    QTRY_COMPARE(changes(app), QStringList({u"+new"_s, u"-y"_s, u"+Y"_s}));

    // In the index.
    select(app, u"-y"_s, u"+Y"_s);
    repository.write(u"other"_s, block + block + "end\n");
    const QString blob = repository.git({u"hash-object"_s, u"-w"_s, u"other"_s});
    repository.git({u"update-index"_s, u"--cacheinfo"_s, u"100644,"_s + blob + u",file"_s});
    app.press(Qt::Key_S);
    expectFailure(app, u"has changed since its diff was shown"_s);
    QCOMPARE(inIndex(repository, u"file"_s), block + block + "end\n");
    QTRY_VERIFY(changes(app).contains(u"-end"_s));

    // The diff is up to date again.
    select(app, u"+new"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "new\n" + block + block + "end\n");

    // Outside of the lines that are shown, when unstaging.
    showFile(app, stagedList, u"file"_s);
    QTRY_COMPARE(changes(app), QStringList({u"+new"_s, u"+end"_s}));
    select(app, u"+new"_s);
    repository.git({u"add"_s, u"file"_s});
    app.press(Qt::Key_U);
    expectFailure(app, u"has changed since its diff was shown"_s);
    QCOMPARE(inIndex(repository, u"file"_s), "new\n" + changed + block);
}

void TestPartialStaging::refusesDiscardWhenTheFileChangedWhileAsking()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "a\nb\nc\n", Qt::Key_R);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+b"_s);
    app.press(Qt::Key_R);
    QTRY_VERIFY(confirmation(app));
    repository.write(u"file"_s, "a\nb\nc\nprecious\n");
    confirm(app);
    expectFailure(app, u"has changed since its diff was shown"_s);
    QCOMPARE(onDisk(repository, u"file"_s), "a\nb\nc\nprecious\n");
    QTRY_COMPARE(changes(app), QStringList({u"+b"_s, u"+c"_s, u"+precious"_s}));
}

void TestPartialStaging::secondKeyPressWaitsForTheNewDiff()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "a\nb\nc\nd\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+b"_s);
    for (int i = 0; i < 20; ++i) {
        app.press(Qt::Key_S);
    }
    QTRY_COMPARE(changes(app), QStringList({u"+c"_s, u"+d"_s}));
    QVERIFY(!app.shows(u"failureDialog"_s));
    QCOMPARE(inIndex(repository, u"file"_s), "a\nb\n");
}

void TestPartialStaging::unavailableWhileWhitespaceIsIgnored()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\nb\n", " a\nB\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+B"_s);
    QCOMPARE(offered(app), QStringList({u"Stage Lines"_s, u"Discard Lines…"_s, u"Stage Hunk"_s, u"Discard Hunk…"_s}));

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    QTRY_COMPARE(changes(app), QStringList({u"-b"_s, u"+B"_s}));
    select(app, u"+B"_s);
    QCOMPARE(offered(app), QStringList());
    for (const Qt::Key key : {Qt::Key_S, Qt::Key_R}) {
        app.press(key);
        app.press(Qt::SHIFT | key);
    }
    QVERIFY(!confirmation(app));
    QCOMPARE(inIndex(repository, u"file"_s), "a\nb\n");

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    app.press(Qt::Key_S); // The incomplete diff is still shown.
    QTRY_COMPARE(changes(app).size(), 4);
    QCOMPARE(inIndex(repository, u"file"_s), "a\nb\n");
    select(app, u"+B"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "a\nb\nB\n");
}

void TestPartialStaging::worksWithAnyAmountOfContext()
{
    TestRepository repository;
    // Without context, only the line numbers would say which of these is meant.
    setUp(repository, u"file"_s, "x\nx\nx\nx\nx\nx\nx\nx\n", "x\n1\nx\nx\n2\nx\nx\nx\n3\nx\nx\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);

    select(app, u"+2"_s);
    for (int i = 0; i < 3; ++i) {
        app.press(Qt::CTRL | Qt::Key_Minus);
    }
    QTRY_VERIFY(!hunks(app).contains(u" x"_s));
    select(app, u"+2"_s);
    app.press(Qt::SHIFT | Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "x\nx\nx\n2\nx\nx\nx\nx\nx\n");
    QTRY_COMPARE(changes(app), QStringList({u"+1"_s, u"+3"_s}));

    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_COMPARE(hunks(app).size(), 12);
    select(app, u"+3"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "x\nx\nx\n2\nx\nx\nx\n3\nx\nx\n");
}

void TestPartialStaging::refusesWhenLinesMatchDifferently()
{
    // Without context, Git leaves out the end of a file that is the same, and so finds the added line further up.
    TestRepository repository;
    const QByteArray before = QByteArray("same\n").repeated(1000);
    setUp(repository, u"file"_s, before, before + "same\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    const QString heading = hunks(app).first();
    app.press(Qt::CTRL | Qt::Key_2);
    for (int i = 0; i < 3; ++i) {
        app.press(Qt::CTRL | Qt::Key_Minus);
    }
    QTRY_COMPARE(hunks(app).size(), 2);
    QVERIFY(!hunks(app).first().contains(u"+1001 "_s));

    select(app, u"+same"_s);
    app.press(Qt::Key_S);
    expectFailure(app, u"Show more context"_s);
    QCOMPARE(inIndex(repository, u"file"_s), before);
}

void TestPartialStaging::userSettingsDoNotMatter()
{
    TestRepository repository;
    for (const auto &[name, value] : {std::pair(u"apply.whitespace"_s, u"fix"_s),
                                      std::pair(u"apply.ignoreWhitespace"_s, u"change"_s),
                                      std::pair(u"core.whitespace"_s, u"trailing-space,space-before-tab,tab-in-indent"_s),
                                      std::pair(u"diff.noprefix"_s, u"true"_s),
                                      std::pair(u"diff.mnemonicPrefix"_s, u"true"_s),
                                      std::pair(u"diff.suppressBlankEmpty"_s, u"true"_s),
                                      std::pair(u"diff.interHunkContext"_s, u"5"_s),
                                      std::pair(u"diff.external"_s, u"false"_s),
                                      std::pair(u"diff.upper.textconv"_s, u"tr a-z A-Z <"_s),
                                      std::pair(u"color.ui"_s, u"always"_s)}) {
        repository.git({u"config"_s, name, value});
    }
    repository.write(u".gitattributes"_s, "* diff=upper\n");
    const QByteArray before = "a\n\nb\n";
    setUp(repository, u"file"_s, before, "a\n\n \t x  \ny \nb\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+ \t x  "_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "a\n\n \t x  \nb\n");
    QTRY_COMPARE(changes(app), QStringList{u"+y "_s});

    // With this, Git converts line endings between the index and the disk.
    repository.git({u"config"_s, u"core.autocrlf"_s, u"true"_s});
    repository.write(u"file"_s, "a\r\n\r\n \t x  \r\nb\r\nc\r\nd\r\n");
    app.press(Qt::Key_F5);
    QTRY_COMPARE(changes(app), QStringList({u"+c"_s, u"+d"_s}));
    select(app, u"+c"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "a\n\n \t x  \nb\nc\n");
    QTRY_COMPARE(changes(app), QStringList{u"+d"_s});
    select(app, u"+d"_s);
    act(app, Qt::Key_R);
    QTRY_COMPARE(onDisk(repository, u"file"_s), "a\r\n\r\n \t x  \r\nb\r\nc\r\n");
}

void TestPartialStaging::unusualNames_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("dash") << u"-"_s;
    QTest::newRow("option") << u"--cached"_s;
    QTest::newRow("quotes and spaces") << u" a \"b\" \\c "_s;
    QTest::newRow("wildcards") << u":(glob)[a]*?"_s;
    QTest::newRow("not ASCII") << u"Grüße/日本"_s;
    QTest::newRow("tab") << u"a\tb"_s;
}

void TestPartialStaging::unusualNames()
{
    QFETCH(const QString, name);
    TestRepository repository;
    repository.write(u"a"_s, "decoy\n");
    repository.commit(u"First"_s);
    repository.write(name, "1\n2\n3\n");
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.workingRows().isEmpty());
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(!changes(app).isEmpty());

    // New, then changed: these are different kinds of patches.
    select(app, u"+1"_s, u"+2"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(changes(app), QStringList{u"+3"_s});
    QCOMPARE(inIndex(repository, name), "1\n2\n");
    select(app, u"+3"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, name), "1\n2\n3\n");
    QTRY_COMPARE(changes(app).size(), 3);
    select(app, u"+2"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, name), "1\n3\n");
    QCOMPARE(onDisk(repository, name), "1\n2\n3\n");
}

void TestPartialStaging::offersOnlyWhatApplies()
{
    TestRepository repository;
    repository.write(u"both"_s, "base\n");
    repository.write(u"file"_s, "a\n");
    repository.git({u"add"_s, u"--all"_s});
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s});
    repository.write(u"both"_s, "theirs\n");
    repository.commit(u"Theirs"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"both"_s, "ours\n");
    repository.commit(u"Ours"_s);
    repository.git({u"-c"_s, u"alias.try=!git merge --quiet other >/dev/null || true"_s, u"try"_s});
    repository.write(u"file"_s, "a\nb\n");
    repository.git({u"add"_s, u"file"_s});
    repository.write(u"file"_s, "a\nb\nc\n");
    QFile::link(u"file"_s, repository.path(u"link"_s));
    AppDriver app({repository.path()});

    showFile(app, unstagedList, u"file"_s);
    app.press(Qt::CTRL | Qt::Key_2);
    app.press(Qt::CTRL | Qt::Key_Home);
    QCOMPARE(offered(app), QStringList()); // Above the first hunk.
    // A click with the right button says which line is meant.
    openMenuOn(app, u"+c"_s);
    QCOMPARE(app.enabledEntries(u"viewerMenu"_s).first(4), QStringList({u"Stage Lines"_s, u"Discard Lines…"_s, u"Stage Hunk"_s, u"Discard Hunk…"_s}));
    closeMenu(app);
    openMenuOn(app, u" a"_s);
    QCOMPARE(app.enabledEntries(u"viewerMenu"_s).first(2), QStringList({u"Stage Hunk"_s, u"Discard Hunk…"_s}));
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"viewerMenu"_s)));
    app.choose(u"viewerMenu"_s, u"Stage Hunk"_s);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "a\nb\nc\n");

    app.find(u"commitWindow"_s)->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
    showFile(app, stagedList, u"file"_s);
    QTRY_COMPARE(changes(app).size(), 2);
    select(app, u"+b"_s);
    QCOMPARE(offered(app), QStringList({u"Unstage Lines"_s, u"Unstage Hunk"_s}));

    showFile(app, unstagedList, u"both"_s);
    app.press(Qt::CTRL | Qt::Key_2);
    app.press(Qt::CTRL | Qt::Key_End);
    QCOMPARE(offered(app), QStringList());
    showFile(app, unstagedList, u"link"_s);
    select(app, u"+file"_s);
    QCOMPARE(offered(app), QStringList());
}

void TestPartialStaging::lettersAreTypedInTheSearchField()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "a\nsurf\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+surf"_s);
    app.press(Qt::CTRL | Qt::Key_F);
    auto *field = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    QVERIFY(field);
    field->clear();
    for (const Qt::Key key : {Qt::Key_S, Qt::Key_U, Qt::Key_R}) {
        app.press(key);
    }
    QCOMPARE(field->text(), u"sur"_s);
    QVERIFY(!confirmation(app));
    QCOMPARE(inIndex(repository, u"file"_s), "a\n");
}

void TestPartialStaging::discardNamesWhatIsLost()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "old\n", "new one\nnew two\n", Qt::Key_R);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Escape}) {
        select(app, u"-old"_s, u"+new two"_s);
        app.press(Qt::Key_R);
        QTRY_VERIFY(confirmation(app));
        for (const QString &text : {u"Discard 3 changed lines in “file”?"_s, u"2 added lines will be deleted"_s, u"1 removed line will be put back"_s, u"• -old"_s, u"• +new one"_s, u"• +new two"_s}) {
            QVERIFY2(confirmationText(app).contains(text), qPrintable(confirmationText(app)));
        }
        app.press(key);
        returnToCommitWindow(app);
        QTest::qWait(50); // Nothing should happen.
        QCOMPARE(onDisk(repository, u"file"_s), "new one\nnew two\n");
    }
}

void TestPartialStaging::discardsFiles()
{
    TestRepository repository;
    for (const QString &name : {u"changed"_s, u"deleted"_s, u"becomes folder"_s, u"folder/becomes file"_s, u"staged too"_s, u"kept"_s}) {
        repository.write(name, "committed\r\n");
    }
    repository.commit(u"First"_s);
    repository.write(u"staged too"_s, "staged\n");
    repository.git({u"add"_s, u"staged too"_s});
    for (const QString &name : {u"changed"_s, u"staged too"_s, u"kept"_s, u"new/in a folder"_s, u"new too"_s}) {
        repository.write(name, "unstaged\n");
    }
    for (const QString &name : {u"deleted"_s, u"becomes folder"_s, u"folder/becomes file"_s}) {
        QFile::remove(repository.path(name));
    }
    QDir().rmdir(repository.path(u"folder"_s));
    repository.write(u"folder"_s, "now a file\n");
    repository.write(u"becomes folder/file"_s, "in a folder\n");
    repository.write(u"intended"_s, "intended\n");
    repository.git({u"add"_s, u"--intent-to-add"_s, u"intended"_s});
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"changed"_s);
    QCOMPARE(files(app, unstagedList).size(), 11);

    // One file, by its context menu's key.
    app.press(Qt::Key_R);
    QTRY_VERIFY(confirmationText(app).startsWith(u"Discard the unstaged changes to “changed”?"_s));
    confirm(app);
    QTRY_COMPARE(files(app, unstagedList).size(), 10);
    QCOMPARE(onDisk(repository, u"changed"_s), "committed\r\n");

    // All others but one.
    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_A);
    clickFile(app, unstagedList, u"kept"_s, Qt::ControlModifier);
    app.press(Qt::Key_R);
    QTRY_VERIFY(confirmation(app));
    for (const QString &text : {u"Discard the unstaged changes to 9 files?"_s, u"5 files that Git has no copy of will be deleted."_s, u"new too (will be deleted)"_s, u"deleted (will be put back)"_s, u"• staged too"_s}) {
        QVERIFY2(confirmationText(app).contains(text), qPrintable(confirmationText(app)));
    }
    confirm(app);
    QTRY_COMPARE(files(app, unstagedList), QStringList{u"kept, modified"_s});
    QCOMPARE(status(repository), u" M kept\nM  \"staged too\""_s);
    QCOMPARE(onDisk(repository, u"staged too"_s), "staged\n");
    QCOMPARE(onDisk(repository, u"becomes folder"_s), "committed\r\n");
    QCOMPARE(onDisk(repository, u"folder/becomes file"_s), "committed\r\n");
    QVERIFY(!QFile::exists(repository.path(u"new"_s)));
}

void TestPartialStaging::discardingFilesNeedsConsent()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "b\n", Qt::Key_R);
    repository.write(u"new"_s, "new\n");
    TestRepository::at(repository.path()).git({u"init"_s, u"--quiet"_s, u"nested"_s});
    repository.write(u"nested/file"_s, "inside\n");
    const QString before = status(repository);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Escape}) {
        app.press(Qt::CTRL | Qt::Key_1);
        clickFile(app, unstagedList, u"file"_s);
        clickFile(app, unstagedList, u"new"_s, Qt::ControlModifier);
        app.press(Qt::Key_R);
        QTRY_VERIFY(confirmation(app));
        app.press(key);
        returnToCommitWindow(app);
        QTest::qWait(50); // Nothing should happen.
        QCOMPARE(status(repository), before);
        QCOMPARE(onDisk(repository, u"new"_s), "new\n");
    }

    // A repository inside this one is never deleted.
    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_A);
    app.press(Qt::Key_R);
    QVERIFY(!confirmation(app));
}

void TestPartialStaging::discardRefusesChangedFiles()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "b\n", Qt::Key_R);
    repository.write(u"new"_s, "1\n");
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    clickFile(app, unstagedList, u"new"_s, Qt::ControlModifier);
    QTRY_COMPARE(changes(app), QStringList{u"+1"_s});

    // Of the same size, and before the user is even asked.
    repository.write(u"new"_s, "2\n");
    app.press(Qt::Key_R);
    confirm(app);
    expectFailure(app, u"new has changed since it was shown"_s);
    QCOMPARE(onDisk(repository, u"file"_s), "b\n");
    QCOMPARE(onDisk(repository, u"new"_s), "2\n");
    QTRY_COMPARE(changes(app), QStringList{u"+2"_s});

    app.press(Qt::Key_R);
    confirm(app);
    QTRY_COMPARE(status(repository), QString());
}

void TestPartialStaging::discardNeverDeletesWhatIsInTheWay()
{
    TestRepository repository;
    repository.write(u"becomes folder"_s, "file\n");
    repository.write(u"folder/file"_s, "file\n");
    repository.commit(u"First"_s);
    QFile::remove(repository.path(u"becomes folder"_s));
    repository.write(u"becomes folder/precious"_s, "precious\n");
    QFile::remove(repository.path(u"folder/file"_s));
    QDir().rmdir(repository.path(u"folder"_s));
    repository.write(u"folder"_s, "precious\n");
    AppDriver app({repository.path()});

    showFile(app, unstagedList, u"becomes folder"_s);
    app.press(Qt::Key_R);
    confirm(app);
    expectFailure(app, u"becomes folder is in its place"_s);
    QCOMPARE(onDisk(repository, u"becomes folder/precious"_s), "precious\n");

    showFile(app, unstagedList, u"folder/file"_s);
    app.press(Qt::Key_R);
    confirm(app);
    expectFailure(app, u"folder is in its place"_s);
    QCOMPARE(onDisk(repository, u"folder"_s), "precious\n");

    // Nor do the commands for lines.
    showFile(app, unstagedList, u"becomes folder"_s);
    select(app, u"-file"_s);
    act(app, Qt::Key_R);
    QTRY_VERIFY(app.shows(u"failureDialog"_s));
    QCOMPARE(onDisk(repository, u"becomes folder/precious"_s), "precious\n");
}

APP_TEST_MAIN(TestPartialStaging)
#include "test_partialstaging.moc"
