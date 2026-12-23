#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTreeView>

using namespace Qt::StringLiterals;

namespace
{
/// Whether the left panel has this row.
bool lists(const AppDriver &app, const QString &text)
{
    const auto *view = app.find<QTreeView>(u"refsTree"_s);
    return view && !view->model()->match(view->model()->index(0, 0), Qt::DisplayRole, text, 1, Qt::MatchExactly | Qt::MatchRecursive).isEmpty();
}

/// The window has finished opening and lists the worktree with this row as the open one.
bool isOpen(const AppDriver &app, const QString &text)
{
    const auto *view = app.find<QTreeView>(u"refsTree"_s);
    if (!view) {
        return false;
    }
    const QModelIndexList rows = view->model()->match(view->model()->index(0, 0), Qt::DisplayRole, text, 1, Qt::MatchExactly | Qt::MatchRecursive);
    return !rows.isEmpty() && rows.first().data(Qt::AccessibleTextRole).toString().endsWith(u"open in this window"_s);
}

/// Adds a worktree on the new branch side and returns its path.
QString addWorktree(const TestRepository &repository, const QString &path)
{
    repository.git({u"worktree"_s, u"add"_s, u"--quiet"_s, u"-b"_s, u"side"_s, path});
    return path;
}

const QString mainRow = u"project: main (main worktree)"_s;
const QString linkedRow = u"linked: side"_s;
}

class TestOpenWorktree : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void opensFromThePanel_data();
    void opensFromThePanel();
    void openOneCannotBeOpened();
    void bareRepositoryCannotBeOpened();
    void enterInTheSearchOpensNothing();
    void explainsAMissingFolder_data();
    void explainsAMissingFolder();
    void brokenOneDoesNotOpenTheRepositoryAroundIt_data();
    void brokenOneDoesNotOpenTheRepositoryAroundIt();
    void offersToOpenTheWorktreeThatHasTheBranch();
    void unfinishedMessageStaysWithItsWorktree();
    void explainsANameThatIsNotUtf8();
    void opensTheMainWorktreeOfASubmodule();
    void explainsAMainWorktreeWhoseFolderIsUnknown();
};

void TestOpenWorktree::opensFromThePanel_data()
{
    QTest::addColumn<QString>("way");
    QTest::newRow("double-click") << u"double-click"_s;
    QTest::newRow("Return") << u"Return"_s;
    QTest::newRow("Enter") << u"Enter"_s;
    QTest::newRow("menu") << u"menu"_s;
}

void TestOpenWorktree::opensFromThePanel()
{
    QFETCH(const QString, way);
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    QTRY_VERIFY(lists(app, linkedRow));

    if (way == u"double-click"_s) {
        app.doubleClickRef(linkedRow);
    } else if (way == u"menu"_s) {
        app.openRefMenu(linkedRow);
        app.choose(u"worktreeMenu"_s, u"Open Worktree"_s);
    } else {
        app.clickRef(linkedRow);
        app.press(way == u"Return"_s ? Qt::Key_Return : Qt::Key_Enter);
    }

    QTRY_VERIFY(app.title().startsWith(u"linked (side)"_s));
    QTRY_VERIFY(isOpen(app, linkedRow));
    QCOMPARE(app.message(), QString());
}

void TestOpenWorktree::openOneCannotBeOpened()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    QTRY_VERIFY(isOpen(app, mainRow));

    app.openRefMenu(mainRow);
    QCOMPARE(app.disabledEntries(u"worktreeMenu"_s), QStringList({u"Open Worktree"_s}));
    app.press(Qt::Key_Escape);

    app.openRefMenu(linkedRow);
    QCOMPARE(app.enabledEntries(u"worktreeMenu"_s), QStringList({u"Open Worktree"_s}));
}

void TestOpenWorktree::bareRepositoryCannotBeOpened()
{
    const TestRepository source = Fixtures::linear();
    const QString bare = newTemporaryDirectory() + u"/server.git"_s;
    source.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, bare});
    const QString linked = newTemporaryDirectory() + u"/linked"_s;
    addWorktree(TestRepository::at(bare), linked);
    AppDriver app({linked});
    const QString bareRow = u"server.git: bare (main worktree)"_s;
    QTRY_VERIFY(lists(app, bareRow));

    app.openRefMenu(bareRow);

    QCOMPARE(app.disabledEntries(u"worktreeMenu"_s), QStringList({u"Open Worktree"_s}));
}

void TestOpenWorktree::enterInTheSearchOpensNothing()
{
    Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    QTRY_VERIFY(lists(app, linkedRow));
    app.clickRef(linkedRow);

    app.press(Qt::Key_F3);
    QTest::keyClicks(app.find<QLineEdit>(u"refsSearch"_s), u"side"_s);
    app.press(Qt::Key_Return);
    // Give a wrong opening the time that a refresh takes.
    repositories.main.commit(u"Later"_s);
    app.press(Qt::Key_F5);
    QTRY_VERIFY(app.subjects().contains(u"Later"_s));
    QVERIFY2(app.title().startsWith(u"project (main)"_s), qPrintable(app.title()));
}

void TestOpenWorktree::explainsAMissingFolder_data()
{
    QTest::addColumn<bool>("isLocked");
    QTest::addColumn<bool>("isGoneBefore");
    QTest::newRow("gone") << false << true;
    QTest::newRow("gone since the last refresh") << false << false;
    QTest::newRow("locked") << true << true;
}

void TestOpenWorktree::explainsAMissingFolder()
{
    QFETCH(const bool, isLocked);
    QFETCH(const bool, isGoneBefore);
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    const QString path = repositories.linked.path();
    QString row = linkedRow;
    if (isLocked) {
        repositories.main.git({u"worktree"_s, u"lock"_s, u"--reason"_s, u"On the USB drive"_s, path});
    }
    if (isGoneBefore) {
        QVERIFY(QDir(path).removeRecursively());
        row += isLocked ? u" (locked, folder missing)"_s : u" (folder missing)"_s;
    }
    AppDriver app({repositories.main.path()});
    QTRY_VERIFY(lists(app, row));
    if (!isGoneBefore) {
        QVERIFY(QDir(path).removeRecursively());
    }

    app.doubleClickRef(row);

    QTRY_VERIFY2(app.message().contains(path) && app.message().contains(u"Its folder is missing"_s), qPrintable(app.message()));
    QCOMPARE(app.message().contains(u"On the USB drive"_s), isLocked);
    QVERIFY(app.title().startsWith(u"project (main)"_s));
}

void TestOpenWorktree::brokenOneDoesNotOpenTheRepositoryAroundIt_data()
{
    QTest::addColumn<bool>("isBare");
    QTest::newRow("with files") << false;
    QTest::newRow("bare") << true;
}

void TestOpenWorktree::brokenOneDoesNotOpenTheRepositoryAroundIt()
{
    QFETCH(const bool, isBare);
    const TestRepository outer = Fixtures::linear();
    const TestRepository repository = Fixtures::linear();
    const QString path = addWorktree(repository, outer.path(isBare ? u".git/objects/nested"_s : u"nested"_s));
    outer.git({u"config"_s, u"core.bare"_s, isBare ? u"true"_s : u"false"_s});
    QVERIFY(QFile::remove(path + u"/.git"_s));
    AppDriver app({repository.path()});
    const QString row = u"nested: side (broken)"_s;
    QTRY_VERIFY(lists(app, row));

    app.doubleClickRef(row);

    QTRY_VERIFY2(app.message().contains(path) && app.message().contains(u"no longer connected"_s), qPrintable(app.message()));
    QVERIFY(isOpen(app, mainRow));
}

void TestOpenWorktree::explainsANameThatIsNotUtf8()
{
    const TestRepository repository = Fixtures::linear();
    // Such a name can only be made by a shell.
    repository.git({u"-c"_s, u"alias.latin=!git worktree add --quiet -b side \"../$(printf 'z\\351')\""_s, u"latin"_s});
    AppDriver app({repository.path()});
    const QString row = u"z\\xe9: side"_s;
    QTRY_VERIFY(lists(app, row));

    app.doubleClickRef(row);

    QTRY_VERIFY2(app.message().contains(u"z\\xe9"_s) && app.message().contains(u"UTF-8"_s), qPrintable(app.message()));
    QVERIFY(isOpen(app, mainRow));
}

/// Git lists the submodule's Git directory in place of its folder.
void TestOpenWorktree::opensTheMainWorktreeOfASubmodule()
{
    const TestRepository library = Fixtures::linear();
    const TestRepository outer = Fixtures::linear();
    outer.git({u"-c"_s, u"protocol.file.allow=always"_s, u"submodule"_s, u"--quiet"_s, u"add"_s, library.path(), u"library"_s});
    const QString linked = addWorktree(TestRepository::at(outer.path(u"library"_s)), newTemporaryDirectory() + u"/linked"_s);
    AppDriver app({linked});
    const QString row = u"library: main (main worktree)"_s;
    QTRY_VERIFY(lists(app, row));

    app.doubleClickRef(row);

    QTRY_VERIFY(app.title().startsWith(u"library (main)"_s));
    QTRY_VERIFY(isOpen(app, row));
    // It has files, so it wasn't opened as a bare repository.
    QTRY_VERIFY(!app.workingRows().isEmpty());
}

void TestOpenWorktree::explainsAMainWorktreeWhoseFolderIsUnknown()
{
    const TestRepository repository = Fixtures::linear();
    const QString gitDirectory = newTemporaryDirectory() + u"/separate"_s;
    repository.git({u"init"_s, u"--quiet"_s, u"--separate-git-dir"_s, gitDirectory});
    const QString linked = addWorktree(repository, newTemporaryDirectory() + u"/linked"_s);
    AppDriver app({linked});
    const QString row = u"separate: main (main worktree)"_s;
    QTRY_VERIFY(lists(app, row));

    app.doubleClickRef(row);

    QTRY_VERIFY2(app.message().contains(u"Git doesn't know its folder"_s), qPrintable(app.message()));
    QVERIFY(app.title().startsWith(u"linked (side)"_s));
}

void TestOpenWorktree::offersToOpenTheWorktreeThatHasTheBranch()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    QTRY_VERIFY(lists(app, u"side"_s));

    app.doubleClickRef(u"side"_s);
    QTRY_VERIFY(app.shows(u"worktreeExplanation"_s));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(u"worktreeExplanation"_s));

    app.doubleClickRef(u"side"_s);
    QTRY_VERIFY(app.shows(u"openWorktreeButton"_s));
    auto *button = app.find<QPushButton>(u"openWorktreeButton"_s);
    QCOMPARE(KLocalizedString::removeAcceleratorMarker(button->text()), u"Open That Worktree"_s);
    QTest::mouseClick(button, Qt::LeftButton);

    QTRY_VERIFY(isOpen(app, linkedRow));
    QVERIFY(!app.shows(u"worktreeExplanation"_s));
    QCOMPARE(repositories.main.git({u"branch"_s, u"--show-current"_s}), u"main"_s);
}

void TestOpenWorktree::unfinishedMessageStaysWithItsWorktree()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    const auto openCommitWindow = [&app] {
        app.window()->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(app.window()));
        app.press(Qt::CTRL | Qt::Key_Space);
        QTRY_VERIFY(app.shows(u"commitWindow"_s));
        // It says why nothing can be committed once it has read everything.
        QTRY_VERIFY(app.find<QLabel>(u"commitHint"_s) && !app.find<QLabel>(u"commitHint"_s)->text().isEmpty());
    };
    const auto message = [&app] {
        return app.find<QPlainTextEdit>(u"commitMessage"_s);
    };
    QTRY_VERIFY(lists(app, linkedRow));
    QTRY_VERIFY(!app.workingRows().isEmpty());
    openCommitWindow();
    message()->insertPlainText(u"Half a message"_s);

    app.doubleClickRef(linkedRow);
    QTRY_VERIFY(isOpen(app, linkedRow));
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QTRY_VERIFY(!app.workingRows().isEmpty());
    openCommitWindow();
    QCOMPARE(message()->toPlainText(), QString());

    app.doubleClickRef(mainRow);
    QTRY_VERIFY(isOpen(app, mainRow));
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QTRY_VERIFY(!app.workingRows().isEmpty());
    openCommitWindow();
    QCOMPARE(message()->toPlainText(), u"Half a message"_s);
}

APP_TEST_MAIN(TestOpenWorktree)
#include "test_openworktree.moc"
