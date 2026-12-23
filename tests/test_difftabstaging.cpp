#include "partialstaging.h"

#include "app/application.h"
#include "app/commandregistry.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

/// Staging, unstaging and discarding in the main window's Diff tab. What these do to unusual files and lines is tested with the
/// Commit window, which has the same commands.
class TestDiffTabStaging : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void stagesAndUnstagesFiles();
    void discardsFilesAfterAsking();
    void editsAfterAskingAreKept();
    void linesAndHunks();
    void conflictMarkersNeedConfirmation();
    void offersOnlyWhatApplies_data();
    void offersOnlyWhatApplies();
};

namespace
{
const QString list = u"diffPanel"_s;

/// One file each that is staged and not, and both in one.
TestRepository changed()
{
    TestRepository repository;
    for (const QString &name : {u"a"_s, u"b"_s, u"c"_s}) {
        repository.write(name, "one\ntwo\nthree\n");
    }
    repository.commit(u"First"_s);
    repository.write(u"a"_s, "one\nTWO\nthree\nfour\n");
    repository.write(u"b"_s, "one\nTWO\nthree\nfour\n");
    repository.write(u"c"_s, "one\nTWO\nthree\nfour\n");
    repository.git({u"add"_s, u"c"_s});
    return repository;
}

/// Shows one file of the row for uncommitted work or commit in the Diff tab, with the focus in the list.
void showInTab(const AppDriver &app, const QString &row, const QString &name)
{
    QTRY_VERIFY(!app.subjects().isEmpty());
    app.clickCommit(row);
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(tree(app, list) && !tree(app, list)->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).isEmpty());
    clickFile(app, list, name);
    QTRY_VERIFY(!hunks(app).isEmpty());
}

void goAhead(const AppDriver &app)
{
    QTRY_VERIFY(app.shows(u"confirmation"_s));
    QCOMPARE(app.find(u"confirmation"_s)->parentWidget(), app.window());
    app.find<QPushButton>(u"confirmButton"_s)->click();
}

/// What the context menu of the selected file has for it, of the commands tested here.
QStringList offeredForFile(const AppDriver &app)
{
    QWidget *view = tree(app, list)->viewport();
    QContextMenuEvent event(QContextMenuEvent::Keyboard, {}, view->mapToGlobal(QPoint()));
    QApplication::sendEvent(view, &event);
    QStringList entries = app.enabledEntries(u"changedFileMenu"_s);
    app.find<QMenu>(u"changedFileMenu"_s)->close();
    entries.removeIf([](const QString &entry) {
        return !QStringList{u"Stage"_s, u"Unstage"_s, u"Discard Changes…"_s}.contains(entry);
    });
    return entries;
}
}

void TestDiffTabStaging::stagesAndUnstagesFiles()
{
    const TestRepository repository = changed();
    AppDriver app({repository.path()});
    showInTab(app, u"Working directory"_s, u"a"_s);

    app.press(Qt::Key_S);
    QTRY_COMPARE(status(repository), u"M  a\n M b\nM  c"_s);
    // The next file is selected, and the keys go on working.
    QTRY_COMPARE(files(app, list), QStringList{u"b, modified"_s});
    QTRY_VERIFY(!tree(app, list)->selectedItems().isEmpty());
    QTRY_VERIFY(!hunks(app).isEmpty());
    app.press(Qt::Key_S);
    QTRY_COMPARE(status(repository), u"M  a\nM  b\nM  c"_s);

    showInTab(app, u"Commit index"_s, u"c"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(status(repository), u"M  a\nM  b\n M c"_s);
}

void TestDiffTabStaging::discardsFilesAfterAsking()
{
    const TestRepository repository = changed();
    AppDriver app({repository.path()});
    showInTab(app, u"Working directory"_s, u"a"_s);

    app.press(Qt::Key_R);
    QTRY_VERIFY2(app.confirmation().contains(u"Discard the unstaged changes to “a”?"_s), qPrintable(app.confirmation()));
    app.press(Qt::Key_Return);
    QTRY_VERIFY(!app.shows(u"confirmation"_s));
    QCOMPARE(onDisk(repository, u"a"_s), "one\nTWO\nthree\nfour\n");

    app.window()->activateWindow();
    app.press(Qt::Key_R);
    goAhead(app);
    QTRY_COMPARE(onDisk(repository, u"a"_s), "one\ntwo\nthree\n");
    QCOMPARE(status(repository), u" M b\nM  c"_s);
}

void TestDiffTabStaging::editsAfterAskingAreKept()
{
    const TestRepository repository = changed();
    AppDriver app({repository.path()});
    showInTab(app, u"Working directory"_s, u"a"_s);

    app.press(Qt::Key_R);
    QTRY_VERIFY(app.shows(u"confirmation"_s));
    repository.write(u"a"_s, "written meanwhile\n");
    goAhead(app);

    QTRY_VERIFY(app.shows(u"failureOutput"_s));
    QVERIFY(app.find<QPlainTextEdit>(u"failureOutput"_s)->toPlainText().contains(u"has changed since it was shown"_s));
    QCOMPARE(onDisk(repository, u"a"_s), "written meanwhile\n");
}

void TestDiffTabStaging::linesAndHunks()
{
    const TestRepository repository = changed();
    AppDriver app({repository.path()});
    showInTab(app, u"Working directory"_s, u"a"_s);

    select(app, u"+four"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"a"_s), "one\ntwo\nthree\nfour\n");
    QTRY_COMPARE(changes(app), QStringList({u"-two"_s, u"+TWO"_s}));
    select(app, u"+TWO"_s);
    app.press(Qt::SHIFT | Qt::Key_R);
    QTRY_VERIFY2(app.confirmation().contains(u"Discard 2 changed lines in “a”?"_s), qPrintable(app.confirmation()));
    goAhead(app);
    QTRY_COMPARE(onDisk(repository, u"a"_s), "one\ntwo\nthree\nfour\n");

    showInTab(app, u"Commit index"_s, u"c"_s);
    select(app, u"+four"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"c"_s), "one\nTWO\nthree\n");
    QTRY_COMPARE(changes(app), QStringList({u"-two"_s, u"+TWO"_s}));
    select(app, u"+TWO"_s);
    app.press(Qt::SHIFT | Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"c"_s), "one\ntwo\nthree\n");
    QCOMPARE(onDisk(repository, u"c"_s), "one\nTWO\nthree\nfour\n");
}

void TestDiffTabStaging::conflictMarkersNeedConfirmation()
{
    const TestRepository repository = Fixtures::conflicting();
    // Git reports the conflict as a failure.
    repository.git({u"-c"_s, u"alias.try=!git merge --quiet topic >/dev/null || true"_s, u"try"_s});
    AppDriver app({repository.path()});
    showInTab(app, u"Working directory"_s, u"shared.txt"_s);

    app.press(Qt::Key_S);
    QTRY_VERIFY2(app.confirmation().contains(u"• shared.txt"_s), qPrintable(app.confirmation()));
    goAhead(app);
    QTRY_VERIFY(!status(repository).contains(u"UU"_s));
}

void TestDiffTabStaging::offersOnlyWhatApplies_data()
{
    QTest::addColumn<QString>("row");
    QTest::addColumn<QString>("file");
    QTest::addColumn<QStringList>("ofFile");
    QTest::addColumn<QStringList>("ofLines");
    QTest::newRow("working directory") << u"Working directory"_s << u"a"_s << QStringList{u"Stage"_s, u"Discard Changes…"_s}
                                       << QStringList{u"Stage Lines"_s, u"Discard Lines…"_s, u"Stage Hunk"_s, u"Discard Hunk…"_s};
    QTest::newRow("index") << u"Commit index"_s << u"c"_s << QStringList{u"Unstage"_s} << QStringList{u"Unstage Lines"_s, u"Unstage Hunk"_s};
    QTest::newRow("commit") << u"First"_s << u"a"_s << QStringList() << QStringList();
    QTest::newRow("commit compared with the working directory") << u"compare"_s << u"a"_s << QStringList() << QStringList();
}

void TestDiffTabStaging::offersOnlyWhatApplies()
{
    QFETCH(const QString, row);
    QFETCH(const QString, file);
    QFETCH(const QStringList, ofFile);
    QFETCH(const QStringList, ofLines);
    const TestRepository repository = changed();
    const QString before = status(repository);
    AppDriver app({repository.path()});
    if (row == u"compare"_s) {
        QTRY_VERIFY(!app.subjects().isEmpty());
        app.clickCommit(u"First"_s);
        app.press(Qt::CTRL | Qt::Key_D);
        app.press(Qt::CTRL | Qt::Key_3);
        QTRY_VERIFY(tree(app, list) && files(app, list).size() == 3);
        clickFile(app, list, file);
        QTRY_VERIFY(!hunks(app).isEmpty());
    } else {
        showInTab(app, row, file);
    }

    QCOMPARE(offeredForFile(app), ofFile);
    if (ofFile.isEmpty()) {
        for (const Qt::Key key : {Qt::Key_S, Qt::Key_U, Qt::Key_R}) {
            app.press(key);
        }
    }
    select(app, row == u"First"_s ? u"+one"_s : u"+four"_s);
    QCOMPARE(offered(app), ofLines);
    if (ofLines.isEmpty()) {
        for (const Qt::Key key : {Qt::Key_S, Qt::Key_U, Qt::Key_R}) {
            app.press(key);
            app.press(Qt::SHIFT | key);
        }
    }
    QVERIFY(!QApplication::activeModalWidget());
    QVERIFY(app.window()->commands()->areChangesAllowed()); // No change is running.
    QCOMPARE(status(repository), before);
}

APP_TEST_MAIN(TestDiffTabStaging)
#include "test_difftabstaging.moc"
