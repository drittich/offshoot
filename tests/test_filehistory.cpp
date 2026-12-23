#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractButton>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTextEdit>
#include <QTreeView>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <filesystem>
#include <fstream>

using namespace Qt::StringLiterals;

namespace
{
const QString historyWindow = u"fileHistoryWindow"_s;

/// Clicks a file in the Diff tab's list, by part of what a screen reader says for it.
void chooseChangedFile(const AppDriver &app, const QString &text, Qt::MouseButton button = Qt::LeftButton)
{
    auto *list = app.find<QTreeWidget>(u"fileList"_s);
    QVERIFY(list);
    for (QTreeWidgetItemIterator it(list, QTreeWidgetItemIterator::NotHidden); *it; ++it) {
        if ((*it)->data(0, Qt::AccessibleTextRole).toString().contains(text)) {
            list->scrollToItem(*it);
            const QPoint position = list->visualItemRect(*it).center();
            QTest::mouseClick(list->viewport(), button, {}, position);
            if (button == Qt::RightButton) {
                QContextMenuEvent event(QContextMenuEvent::Mouse, position, list->viewport()->mapToGlobal(position));
                QApplication::sendEvent(list->viewport(), &event);
            }
            return;
        }
    }
    QFAIL(qPrintable(u"The list has no file "_s + text));
}

/// Goes to a commit's changes and clicks a file there.
void selectChangedFile(const AppDriver &app, const QString &subject, const QString &file)
{
    QTRY_VERIFY(!app.selectedSubjects().isEmpty() || !app.selectedWorkingRows().isEmpty());
    app.clickCommit(subject);
    app.press(Qt::CTRL | Qt::Key_3);
    const auto isListed = [&app, &file] {
        const auto *list = app.find<QTreeWidget>(u"fileList"_s);
        for (QTreeWidgetItemIterator it(const_cast<QTreeWidget *>(list), QTreeWidgetItemIterator::NotHidden); list && *it; ++it) {
            if ((*it)->data(0, Qt::AccessibleTextRole).toString().contains(file)) {
                return true;
            }
        }
        return false;
    };
    QTRY_VERIFY(isListed());
    chooseChangedFile(app, file);
}

void waitForHistory(const AppDriver &app)
{
    QTRY_VERIFY(app.shows(historyWindow));
    QVERIFY(QTest::qWaitForWindowActive(app.find(historyWindow)));
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
}

/// Opens the history of a file in a commit's changes.
void openHistory(const AppDriver &app, const QString &subject, const QString &file)
{
    selectChangedFile(app, subject, file);
    app.press(Qt::Key_H);
    waitForHistory(app);
}

/// Finds a visible widget in the File History window only; the main window has some of the same ones.
template<typename T>
T *historyWidget(const AppDriver &app, const QString &name)
{
    T *widget = app.find<T>(name);
    return widget && widget->window()->objectName() == historyWindow ? widget : nullptr;
}

/// The added and removed lines of the diff shown, without their numbers.
QStringList changedLines(const AppDriver &app)
{
    const auto *view = historyWidget<QPlainTextEdit>(app, u"diffText"_s);
    return view ? view->toPlainText().split(u'\n').filter(QRegularExpression(u"^([+](?![+]{2} )|-(?!-- ))"_s)) : QStringList();
}

/// The text of the file or diff shown.
QString text(const AppDriver &app)
{
    const auto *view = historyWidget<QPlainTextEdit>(app, u"diffText"_s);
    return view ? view->toPlainText() : QString();
}

QString notice(const AppDriver &app)
{
    const auto *label = historyWidget<QLabel>(app, u"diffNotice"_s);
    return label ? label->text() : QString();
}

/// Twenty lines, so that changing one leaves the file recognisable.
QByteArray lines(const QByteArray &first)
{
    QByteArray content = first + '\n';
    for (int i = 2; i <= 20; ++i) {
        content += "line " + QByteArray::number(i) + '\n';
    }
    return content;
}

/// "Create", "Unrelated", "Edit" under the name "old", then "Rename" to "folder/new" and "Edit again".
TestRepository renamed()
{
    TestRepository repository;
    repository.write(u"old"_s, lines("one"));
    repository.commit(u"Create"_s);
    repository.commit(u"Unrelated"_s);
    repository.write(u"old"_s, lines("two"));
    repository.commit(u"Edit"_s);
    repository.write(u"folder/other"_s, "other\n");
    repository.git({u"mv"_s, u"old"_s, u"folder/new"_s});
    repository.commit(u"Rename"_s);
    repository.write(u"folder/new"_s, lines("three"));
    repository.commit(u"Edit again"_s);
    return repository;
}
}

class TestFileHistory : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void listsCommitsThatTouchedTheFile();
    void contextMenusOpenHistory();
    void fileTreeOpensHistory();
    void olderRevisionShowsLaterRenames();
    void renameAfterDeletingAndRestoringIsFollowed();
    void unrelatedFilesWithTheSameNamesAreLeftOut();
    void copyIsNotTheSameFile();
    void branchWithTheOldNameIsIncluded();
    void otherBranchKeepsItsOwnHistory();
    void tabsUseTheNameAtTheSelectedCommit();
    void commitTabGoesToParents();
    void mergeOffersEachParent();
    void deletedFileHasHistory();
    void largeFileIsLoadedOnRequest();
    void unusualPathsWork_data();
    void unusualPathsWork();
    void uncommittedChangesHaveHistory();
    void comparedCommitsHaveHistory();
    void refreshAddsNewCommits();
    void mainWindowStaysUsableWhileLoading();
    void closingWhileLoadingIsSafe();
    void failureIsReported();
    void keysReachEachPart();
    void openingAnotherRepositoryClosesIt();
};

void TestFileHistory::listsCommitsThatTouchedTheFile()
{
    const TestRepository repository = renamed();
    AppDriver app({repository.path()});

    openHistory(app, u"Edit again"_s, u"folder/new"_s);

    QCOMPARE(app.subjects(), QStringList({u"Edit again"_s, u"Rename"_s, u"Edit"_s, u"Create"_s}));
    QCOMPARE(app.selectedSubjects(), QStringList(u"Edit again"_s));
    QTRY_VERIFY(app.commitIndex(u"Edit again"_s).data(Qt::AccessibleTextRole).toString().contains(u"current branch main"_s));
}

void TestFileHistory::contextMenusOpenHistory()
{
    const TestRepository repository = renamed();
    AppDriver app({repository.path()});
    selectChangedFile(app, u"Edit"_s, u"old"_s);

    chooseChangedFile(app, u"old"_s, Qt::RightButton);
    QVERIFY(app.enabledEntries(u"changedFileMenu"_s).contains(u"File History"_s));
    app.choose(u"changedFileMenu"_s, u"File History"_s);

    waitForHistory(app);
    QCOMPARE(app.selectedSubjects(), QStringList(u"Edit"_s));
}

void TestFileHistory::fileTreeOpensHistory()
{
    const TestRepository repository = renamed();
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.press(Qt::CTRL | Qt::Key_4);
    auto *tree = app.find<QTreeView>(u"fileTree"_s);
    QTRY_VERIFY(tree->model()->rowCount() > 0);
    // Folders come first.
    const QModelIndex folder = tree->model()->index(0, 0);
    const auto openMenu = [tree](const QModelIndex &row) {
        const QPoint position = tree->visualRect(row).center();
        QTest::mouseClick(tree->viewport(), Qt::RightButton, {}, position);
        QContextMenuEvent event(QContextMenuEvent::Mouse, position, tree->viewport()->mapToGlobal(position));
        QApplication::sendEvent(tree->viewport(), &event);
    };
    openMenu(folder);
    QVERIFY(app.disabledEntries(u"treeFileMenu"_s).contains(u"File History"_s));
    app.press(Qt::Key_Escape);

    tree->expand(folder);
    const QModelIndex file = tree->model()->index(0, 0, folder);
    QCOMPARE(file.data().toString(), u"new"_s);
    openMenu(file);
    app.choose(u"treeFileMenu"_s, u"File History"_s);
    waitForHistory(app);
    QCOMPARE(app.subjects().size(), 4);
    app.press(Qt::CTRL | Qt::Key_W);
    QTRY_VERIFY(!app.shows(historyWindow));

    app.window()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.window()));
    tree->setFocus();
    app.press(Qt::Key_H);
    waitForHistory(app);
    QCOMPARE(app.subjects().size(), 4);
}

void TestFileHistory::olderRevisionShowsLaterRenames()
{
    const TestRepository repository = renamed();
    AppDriver app({repository.path()});

    openHistory(app, u"Create"_s, u"old"_s);

    QCOMPARE(app.subjects(), QStringList({u"Edit again"_s, u"Rename"_s, u"Edit"_s, u"Create"_s}));
    QCOMPARE(app.selectedSubjects(), QStringList(u"Create"_s));
}

void TestFileHistory::renameAfterDeletingAndRestoringIsFollowed()
{
    TestRepository repository;
    repository.write(u"a"_s, lines("one"));
    repository.commit(u"Create"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"a"_s});
    repository.commit(u"Delete"_s);
    repository.write(u"a"_s, lines("one"));
    repository.commit(u"Restore"_s);
    repository.git({u"mv"_s, u"a"_s, u"b"_s});
    repository.commit(u"To b"_s);
    repository.git({u"mv"_s, u"b"_s, u"a"_s});
    repository.commit(u"Back to a"_s);
    AppDriver app({repository.path()});

    openHistory(app, u"Create"_s, u"a, added"_s);

    QCOMPARE(app.subjects(), QStringList({u"Back to a"_s, u"To b"_s, u"Restore"_s, u"Delete"_s, u"Create"_s}));
}

void TestFileHistory::unrelatedFilesWithTheSameNamesAreLeftOut()
{
    TestRepository repository;
    repository.write(u"new"_s, "something else\n");
    repository.commit(u"Earlier file called new"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"new"_s});
    repository.commit(u"Delete it"_s);
    repository.write(u"old"_s, lines("one"));
    repository.commit(u"Create"_s);
    repository.git({u"mv"_s, u"old"_s, u"new"_s});
    repository.commit(u"Rename"_s);
    repository.write(u"old"_s, "a different file\n");
    repository.commit(u"Later file called old"_s);
    AppDriver app({repository.path()});

    openHistory(app, u"Create"_s, u"old"_s);

    QCOMPARE(app.subjects(), QStringList({u"Rename"_s, u"Create"_s}));
}

void TestFileHistory::copyIsNotTheSameFile()
{
    TestRepository repository;
    repository.write(u"original"_s, lines("one"));
    repository.commit(u"Create"_s);
    repository.write(u"copy"_s, lines("one"));
    repository.commit(u"Copy"_s);
    AppDriver app({repository.path()});

    openHistory(app, u"Copy"_s, u"copy, added"_s);

    QCOMPARE(app.subjects(), QStringList(u"Copy"_s));
}

void TestFileHistory::branchWithTheOldNameIsIncluded()
{
    TestRepository repository;
    repository.write(u"old"_s, lines("one"));
    repository.commit(u"Create"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"side"_s});
    repository.write(u"old"_s, lines("one") + "from the side\n");
    repository.commit(u"Side edit"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"mv"_s, u"old"_s, u"new"_s});
    repository.commit(u"Rename"_s);
    repository.write(u"new"_s, lines("two"));
    repository.commit(u"Main edit"_s);
    repository.git({u"merge"_s, u"--quiet"_s, u"--message"_s, u"Merge"_s, u"side"_s});
    AppDriver app({repository.path()});
    selectChangedFile(app, u"Main edit"_s, u"new"_s);

    app.press(Qt::Key_H);

    waitForHistory(app);
    QStringList subjects = app.subjects();
    QCOMPARE(subjects.takeFirst(), u"Merge"_s);
    QCOMPARE(subjects.takeLast(), u"Create"_s);
    subjects.sort();
    QCOMPARE(subjects, QStringList({u"Main edit"_s, u"Rename"_s, u"Side edit"_s}));
}

void TestFileHistory::otherBranchKeepsItsOwnHistory()
{
    TestRepository repository;
    repository.write(u"file"_s, lines("one"));
    repository.commit(u"Create"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"side"_s});
    repository.write(u"file"_s, lines("two"));
    repository.commit(u"Side edit"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"file"_s, lines("three"));
    repository.commit(u"Main edit"_s);
    AppDriver app({repository.path()});

    openHistory(app, u"Side edit"_s, u"file"_s);

    QCOMPARE(app.subjects(), QStringList({u"Side edit"_s, u"Create"_s}));
}

void TestFileHistory::tabsUseTheNameAtTheSelectedCommit()
{
    const TestRepository repository = renamed();
    AppDriver app({repository.path()});
    openHistory(app, u"Edit again"_s, u"folder/new"_s);
    QVERIFY(app.find(historyWindow)->windowTitle().contains(u"folder/new"_s));
    QTRY_COMPARE(changedLines(app), QStringList({u"-two"_s, u"+three"_s}));

    app.clickCommit(u"Rename"_s);
    QTRY_VERIFY(notice(app).contains(u"old"_s));
    app.clickCommit(u"Edit"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-one"_s, u"+two"_s}));
    QVERIFY(app.find(historyWindow)->windowTitle().contains(u"selected commit: old"_s));
    QVERIFY(!historyWidget<QTreeWidget>(app, u"fileList"_s));

    app.press(Qt::CTRL | Qt::Key_4);
    QTRY_VERIFY(text(app).startsWith(u"two\nline 2\n"_s));
    app.clickCommit(u"Create"_s);
    QTRY_VERIFY(text(app).startsWith(u"one\nline 2\n"_s));
    app.clickCommit(u"Edit again"_s);
    QTRY_VERIFY(text(app).startsWith(u"three\nline 2\n"_s));

    app.press(Qt::CTRL | Qt::Key_2);
    const auto *details = app.find<QTextEdit>(u"commitView"_s);
    QVERIFY(details);
    QTRY_VERIFY(details->toPlainText().contains(repository.id()));
}

void TestFileHistory::commitTabGoesToParents()
{
    const TestRepository repository = renamed();
    AppDriver app({repository.path()});
    openHistory(app, u"Edit"_s, u"old"_s);
    const auto follow = [&app](const QString &id) {
        app.press(Qt::CTRL | Qt::Key_2);
        auto *details = app.find<QTextEdit>(u"commitView"_s);
        QTRY_VERIFY(details->toPlainText().contains(id.first(7)));
        QTextCursor cursor = details->document()->find(id.first(7));
        cursor.setPosition(cursor.selectionStart() + 1);
        QTest::mouseClick(details->viewport(), Qt::LeftButton, {}, details->cursorRect(cursor).center());
    };
    app.clickCommit(u"Edit again"_s);

    follow(repository.id(u"HEAD~1"_s));
    QTRY_COMPARE(app.selectedSubjects(), QStringList(u"Rename"_s));

    // This parent didn't change the file.
    app.clickCommit(u"Edit"_s);
    follow(repository.id(u"HEAD~3"_s));
    QTRY_COMPARE(QApplication::activeWindow(), app.window());
    QTRY_COMPARE(app.selectedSubjects(), QStringList(u"Unrelated"_s));
}

void TestFileHistory::mergeOffersEachParent()
{
    TestRepository repository;
    repository.write(u"file"_s, lines("one"));
    repository.commit(u"Create"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"side"_s});
    repository.write(u"file"_s, lines("one") + "side\n");
    repository.commit(u"Side edit"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"file"_s, lines("two"));
    repository.commit(u"Main edit"_s);
    repository.git({u"merge"_s, u"--quiet"_s, u"--message"_s, u"Merge"_s, u"side"_s});
    AppDriver app({repository.path()});

    openHistory(app, u"Merge"_s, u"file"_s);

    QTRY_COMPARE(changedLines(app), QStringList(u"+side"_s));
    auto *list = historyWidget<QTreeWidget>(app, u"fileList"_s);
    QVERIFY(list);
    QList<QTreeWidgetItem *> files;
    for (QTreeWidgetItemIterator it(list, QTreeWidgetItemIterator::NotHidden | QTreeWidgetItemIterator::Selectable); *it; ++it) {
        files << *it;
    }
    QCOMPARE(files.size(), 2);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(files.last()).center());
    QTRY_COMPARE(changedLines(app), QStringList({u"-one"_s, u"+two"_s}));
}

void TestFileHistory::deletedFileHasHistory()
{
    TestRepository repository;
    repository.write(u"file"_s, "content\n");
    repository.commit(u"Create"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"file"_s});
    repository.commit(u"Delete"_s);
    repository.commit(u"Later"_s);
    AppDriver app({repository.path()});

    openHistory(app, u"Delete"_s, u"file, deleted"_s);

    QCOMPARE(app.subjects(), QStringList({u"Delete"_s, u"Create"_s}));
    QTRY_COMPARE(changedLines(app), QStringList(u"-content"_s));
    app.press(Qt::CTRL | Qt::Key_4);
    QTRY_COMPARE(notice(app), u"This commit deleted “file”."_s);
    app.clickCommit(u"Create"_s);
    QTRY_COMPARE(text(app), u"content"_s);
}

void TestFileHistory::largeFileIsLoadedOnRequest()
{
    TestRepository repository;
    const QByteArray contents = QByteArray("a line of generated text\n").repeated(60'000);
    repository.write(u"data"_s, contents);
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openHistory(app, u"First"_s, u"data"_s);

    app.press(Qt::CTRL | Qt::Key_4);

    QTRY_COMPARE(notice(app), u"This file is large, so it is not shown automatically."_s);
    QTest::mouseClick(app.find<QAbstractButton>(u"loadDiff"_s), Qt::LeftButton);
    QTRY_COMPARE(text(app).size(), contents.size() - 1);
}

void TestFileHistory::unusualPathsWork_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<QString>("shown");
    QTest::newRow("spaces") << QByteArray(" two  words ") << u" two  words "_s;
    QTest::newRow("newline") << QByteArray("two\nlines") << u"two\\nlines"_s;
    QTest::newRow("starts with newline") << QByteArray("\nline") << u"\\nline"_s;
    QTest::newRow("invalid UTF-8") << QByteArray("caf\xe9 \xe9") << u"caf\\xe9 \\xe9"_s;
    QTest::newRow("wildcard") << QByteArray("*") << u"*"_s;
    QTest::newRow("pathspec magic") << QByteArray(":(exclude)x") << u":(exclude)x"_s;
    QTest::newRow("option") << QByteArray("--stat") << u"--stat"_s;
    QTest::newRow("quotes") << QByteArray("\"a\"\\") << u"\"a\"\\"_s;
}

void TestFileHistory::unusualPathsWork()
{
    QFETCH(const QByteArray, path);
    QFETCH(const QString, shown);
    TestRepository repository;
    const std::string folder = repository.path().toStdString() + '/';
    const auto write = [&](const QByteArray &contents) {
        std::ofstream(folder + path.toStdString()) << contents.toStdString();
    };
    write(lines("one"));
    repository.commit(u"First"_s);
    write(lines("two"));
    repository.commit(u"Second"_s);
    std::filesystem::rename(folder + path.toStdString(), folder + "plain");
    repository.commit(u"Rename"_s);
    AppDriver app({repository.path()});

    openHistory(app, u"Second"_s, shown);

    QCOMPARE(app.subjects(), QStringList({u"Rename"_s, u"Second"_s, u"First"_s}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-one"_s, u"+two"_s}));
    app.press(Qt::CTRL | Qt::Key_4);
    QTRY_VERIFY(text(app).startsWith(u"two\nline 2\n"_s));
}

void TestFileHistory::uncommittedChangesHaveHistory()
{
    const TestRepository repository = renamed();
    repository.git({u"mv"_s, u"folder/new"_s, u"moved"_s});
    repository.write(u"brand new"_s, "text\n");
    repository.git({u"add"_s, u"--all"_s});
    AppDriver app({repository.path()});

    // No commit has this file yet.
    selectChangedFile(app, u"Commit index"_s, u"brand new"_s);
    app.press(Qt::Key_H);
    QVERIFY(!app.shows(historyWindow));

    openHistory(app, u"Commit index"_s, u"moved"_s);
    QCOMPARE(app.subjects(), QStringList({u"Edit again"_s, u"Rename"_s, u"Edit"_s, u"Create"_s}));
}

void TestFileHistory::comparedCommitsHaveHistory()
{
    TestRepository repository;
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"side"_s});
    repository.write(u"only here"_s, "text\n");
    repository.commit(u"Side"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.commit(u"Main"_s);
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.clickCommit(u"Side"_s);
    app.clickCommit(u"Main"_s, Qt::ControlModifier);
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(app.find<QTreeWidget>(u"fileList"_s)->topLevelItemCount() > 0);

    // The target never had this file, so it seems deleted there.
    chooseChangedFile(app, u"only here, deleted"_s);
    app.press(Qt::Key_H);

    waitForHistory(app);
    QCOMPARE(app.subjects(), QStringList(u"Side"_s));
}

void TestFileHistory::refreshAddsNewCommits()
{
    TestRepository repository = renamed();
    AppDriver app({repository.path()});
    openHistory(app, u"Edit"_s, u"old"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-one"_s, u"+two"_s}));
    repository.git({u"mv"_s, u"folder/new"_s, u"newest"_s});
    repository.commit(u"Rename again"_s);

    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects(), QStringList({u"Rename again"_s, u"Edit again"_s, u"Rename"_s, u"Edit"_s, u"Create"_s}));
    QCOMPARE(app.selectedSubjects(), QStringList(u"Edit"_s));
    QCOMPARE(changedLines(app), QStringList({u"-one"_s, u"+two"_s}));
}

void TestFileHistory::mainWindowStaysUsableWhileLoading()
{
    const TestRepository repository = Fixtures::large(5000, true);
    AppDriver app({repository.path()});
    selectChangedFile(app, u"Change 5000"_s, u"file"_s);
    app.press(Qt::Key_H);
    QTRY_VERIFY(app.shows(historyWindow));
    QCOMPARE(app.find<QLabel>(u"noCommitsMessage"_s)->text(), u"Reading the history…"_s);

    app.window()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.window()));
    app.clickCommit(u"Change 4999"_s);
    QCOMPARE(app.selectedSubjects(), QStringList(u"Change 4999"_s));

    app.find(historyWindow)->activateWindow();
    waitForHistory(app);
    // Every thousandth commit changes the same file.
    QCOMPARE(app.subjects(), QStringList({u"Change 5000"_s, u"Change 4000"_s, u"Change 3000"_s, u"Change 2000"_s, u"Change 1000"_s}));
}

void TestFileHistory::closingWhileLoadingIsSafe()
{
    const TestRepository repository = Fixtures::large(5000, true);
    AppDriver app({repository.path()});
    selectChangedFile(app, u"Change 5000"_s, u"file"_s);
    app.press(Qt::Key_H);
    QTRY_VERIFY(app.shows(historyWindow));
    const QPointer<QWidget> window = app.find(historyWindow);

    window->close();

    QTRY_VERIFY(!window);
    // Git was stopped with it.
    const auto hasChildren = [] {
        QFile children(u"/proc/self/task/%1/children"_s.arg(QCoreApplication::applicationPid()));
        return children.open(QIODevice::ReadOnly) && !children.readAll().trimmed().isEmpty();
    };
    QTRY_VERIFY_WITH_TIMEOUT(!hasChildren(), 2000);
    QVERIFY(app.message().isEmpty());
}

void TestFileHistory::failureIsReported()
{
    const TestRepository repository = renamed();
    AppDriver app({repository.path()});
    selectChangedFile(app, u"Edit"_s, u"old"_s);
    QVERIFY(QDir(repository.path(u".git"_s)).rename(u"objects"_s, u"gone"_s));

    app.press(Qt::Key_H);

    QTRY_VERIFY(app.shows(historyWindow));
    QVERIFY(QTest::qWaitForWindowActive(app.find(historyWindow)));
    QTRY_VERIFY(app.message().startsWith(u"The file's history could not be read."_s));
}

void TestFileHistory::keysReachEachPart()
{
    const TestRepository repository = renamed();
    AppDriver app({repository.path()});
    openHistory(app, u"Edit"_s, u"old"_s);
    const auto *tabs = app.find<QTabWidget>(u"fileHistoryTabs"_s);
    const auto currentTab = [tabs] {
        return tabs->tabText(tabs->currentIndex()).remove(u'&');
    };
    QTRY_COMPARE(changedLines(app).size(), 2);

    app.press(Qt::CTRL | Qt::Key_3);
    QCOMPARE(currentTab(), u"Diff"_s);
    QCOMPARE(QApplication::focusWidget(), app.find(u"diffText"_s));
    app.press(Qt::CTRL | Qt::Key_Tab);
    QCOMPARE(currentTab(), u"View"_s);
    app.press(Qt::CTRL | Qt::Key_Tab);
    QCOMPARE(currentTab(), u"Blame"_s);
    app.press(Qt::CTRL | Qt::Key_Tab);
    QCOMPARE(currentTab(), u"Commit"_s);
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab);
    QCOMPARE(currentTab(), u"Blame"_s);
    app.press(Qt::CTRL | Qt::Key_1);
    QCOMPARE(QApplication::focusWidget()->objectName(), u"revisionGrid"_s);
    app.press(Qt::Key_Down);
    QTRY_COMPARE(app.selectedSubjects(), QStringList(u"Create"_s));
}

void TestFileHistory::openingAnotherRepositoryClosesIt()
{
    const TestRepository repository = renamed();
    const TestRepository other = Fixtures::linear();
    AppDriver app({repository.path()});
    openHistory(app, u"Edit"_s, u"old"_s);

    app.window()->openRepository(other.path());

    QTRY_VERIFY(!app.shows(historyWindow));
}

APP_TEST_MAIN(TestFileHistory)
#include "test_filehistory.moc"
