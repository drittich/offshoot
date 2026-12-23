#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QLineEdit>
#include <QTreeView>

using namespace Qt::StringLiterals;

namespace
{
/// The ref labels on a commit as a screen reader announces them: everything before the subject.
QString labels(const AppDriver &app, const QString &subject)
{
    const auto *grid = app.find<QAbstractItemView>(u"revisionGrid"_s);
    const qsizetype row = app.subjects().indexOf(subject);
    if (!grid || row < 0) {
        return u"no such commit"_s;
    }
    for (int column = 0; column < grid->model()->columnCount(); ++column) {
        if (grid->model()->headerData(column, Qt::Horizontal).toString() == u"Message"_s) {
            const QString text = grid->model()->index(row, column).data(Qt::AccessibleTextRole).toString();
            return text.endsWith(subject) ? text.chopped(subject.size()).trimmed() : text;
        }
    }
    return u"no Message column"_s;
}

QTreeView *tree(const AppDriver &app)
{
    return app.find<QTreeView>(u"refsTree"_s);
}

/// The rows of the left panel that aren't hidden or inside a closed folder, indented by level.
QStringList treeRows(const AppDriver &app)
{
    QStringList rows;
    const QTreeView *view = tree(app);
    if (!view) {
        return rows;
    }
    for (QModelIndex index = view->model()->index(0, 0); index.isValid(); index = view->indexBelow(index)) {
        if (view->isRowHidden(index.row(), index.parent())) {
            continue;
        }
        QString indent;
        for (QModelIndex parent = index.parent(); parent.isValid(); parent = parent.parent()) {
            indent += u"  "_s;
        }
        rows << indent + index.data().toString();
    }
    return rows;
}

/// The visible row with this text, ignoring its indentation.
QModelIndex treeRow(const AppDriver &app, const QString &text)
{
    const QTreeView *view = tree(app);
    if (!view) {
        return {};
    }
    for (QModelIndex index = view->model()->index(0, 0); index.isValid(); index = view->indexBelow(index)) {
        if (index.data().toString() == text && !view->isRowHidden(index.row(), index.parent())) {
            return index;
        }
    }
    return {};
}

void click(const AppDriver &app, const QString &text)
{
    QTreeView *view = tree(app);
    const QModelIndex index = treeRow(app, text);
    QVERIFY2(index.isValid(), qPrintable(text));
    view->scrollTo(index);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, view->visualRect(index).center());
}

void openFolder(const AppDriver &app, const QString &text)
{
    click(app, text);
    app.press(Qt::Key_Right);
}

/// Creates a bare repository, adds it as a remote and pushes main and all tags to it.
void addRemote(const TestRepository &repository, const QString &name)
{
    const QString path = newTemporaryDirectory() + u"/remote.git"_s;
    repository.git({u"init"_s, u"--quiet"_s, u"--bare"_s, path});
    repository.git({u"remote"_s, u"add"_s, name, path});
    repository.git({u"push"_s, u"--quiet"_s, name, u"main"_s});
}
}

class TestRefs : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void commitsCarryLabels();
    void detachedHeadMarksNoBranchAsCurrent();
    void refreshMovesLabels();
    void treeListsEveryKindOfRef();
    void treeShowsEmptySections();
    void remoteNamesMayContainSlashes();
    void bareRepositoryListsItsRefs();
    void upstreamStateIsShown();
    void refreshKeepsFoldersOpen();
    void openingAnotherRepositoryReplacesTheTree();
    void searchNarrowsTheTree();
    void searchSurvivesRefresh();
};

void TestRefs::commitsCarryLabels()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    repository.git({u"remote"_s, u"set-head"_s, u"origin"_s, u"main"_s});
    repository.git({u"branch"_s, u"topic/one"_s});
    repository.git({u"tag"_s, u"light"_s, u"HEAD~1"_s});
    repository.git({u"tag"_s, u"-m"_s, u"Annotated"_s, u"v1.0"_s, u"HEAD~1"_s});
    // The same short name as a branch, which makes Git's own abbreviations longer.
    repository.git({u"tag"_s, u"main"_s, u"HEAD~2"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(labels(app, u"Commit 3"_s), u"[current branch main] [branch topic/one] [remote branch origin/main]"_s);
    QCOMPARE(labels(app, u"Commit 2"_s), u"[tag light] [tag v1.0]"_s);
    QCOMPARE(labels(app, u"Commit 1"_s), u"[tag main]"_s);
}

void TestRefs::detachedHeadMarksNoBranchAsCurrent()
{
    const TestRepository repository = Fixtures::detachedHead();

    AppDriver app({repository.path()});

    QTRY_COMPARE(labels(app, u"Commit 3"_s), u"[branch main]"_s);
}

void TestRefs::refreshMovesLabels()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(labels(app, u"Commit 3"_s), u"[current branch main]"_s);

    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s, u"HEAD~1"_s});
    app.press(Qt::Key_F5);

    QTRY_COMPARE(labels(app, u"Commit 2"_s), u"[current branch other]"_s);
    QCOMPARE(labels(app, u"Commit 3"_s), u"[branch main]"_s);
}

void TestRefs::treeListsEveryKindOfRef()
{
    TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    addRemote(repository, u"empty"_s);
    repository.git({u"update-ref"_s, u"-d"_s, u"refs/remotes/empty/main"_s});
    repository.git({u"remote"_s, u"set-head"_s, u"origin"_s, u"main"_s});
    repository.git({u"branch"_s, u"fix/ui/menu"_s});
    repository.git({u"branch"_s, u"fix/crash"_s});
    repository.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"fix/crash"_s});
    repository.git({u"tag"_s, u"v1.0"_s});
    repository.git({u"tag"_s, u"release/2"_s});
    repository.git({u"config"_s, u"log.date"_s, u"iso"_s});
    repository.write(u"Commit 1.txt"_s, "older\n");
    repository.git({u"stash"_s, u"push"_s, u"--quiet"_s, u"-m"_s, u"Older work"_s});
    repository.write(u"Commit 1.txt"_s, "newer\n");
    repository.git({u"stash"_s, u"push"_s, u"--quiet"_s, u"-m"_s, u"Newer work"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(treeRows(app),
                 QStringList({u"Branches (3)"_s,
                              u"  fix"_s,
                              u"  main"_s,
                              u"Remotes (2)"_s,
                              u"  empty (0)"_s,
                              u"  origin (2)"_s,
                              u"Tags (2)"_s,
                              u"Stashes (2)"_s}));

    openFolder(app, u"fix"_s);
    openFolder(app, u"ui"_s);
    openFolder(app, u"origin (2)"_s);
    openFolder(app, u"Tags (2)"_s);
    openFolder(app, u"Stashes (2)"_s);

    QCOMPARE(treeRows(app),
             QStringList({u"Branches (3)"_s,
                          u"  fix"_s,
                          u"    crash"_s,
                          u"    ui"_s,
                          u"      menu"_s,
                          u"  main"_s,
                          u"Remotes (2)"_s,
                          u"  empty (0)"_s,
                          u"  origin (2)"_s,
                          u"    fix"_s,
                          u"    main"_s,
                          u"Tags (2)"_s,
                          u"  release"_s,
                          u"  v1.0"_s,
                          u"Stashes (2)"_s,
                          u"  stash@{0}: On main: Newer work"_s,
                          u"  stash@{1}: On main: Older work"_s}));
    QCOMPARE(treeRow(app, u"main"_s).data(Qt::AccessibleTextRole).toString(), u"main, current branch"_s);
}

void TestRefs::treeShowsEmptySections()
{
    TestRepository repository = Fixtures::empty();

    AppDriver app({repository.path()});

    QTRY_COMPARE(treeRows(app), QStringList({u"Branches (0)"_s, u"Remotes (0)"_s, u"Tags (0)"_s, u"Stashes (0)"_s}));
    QCOMPARE(app.message(), QString());

    repository.commit(u"First"_s);
    app.press(Qt::Key_F5);
    QTRY_COMPARE(treeRows(app).mid(0, 2), QStringList({u"Branches (1)"_s, u"  main"_s}));
}

void TestRefs::remoteNamesMayContainSlashes()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"team/alice"_s);
    // Left behind by a remote that is no longer configured.
    repository.git({u"update-ref"_s, u"refs/remotes/old/topic"_s, u"HEAD"_s});

    AppDriver app({repository.path()});

    QTRY_VERIFY(treeRow(app, u"team/alice (1)"_s).isValid());
    openFolder(app, u"team/alice (1)"_s);
    openFolder(app, u"old (1)"_s);
    QCOMPARE(treeRows(app).mid(2, 5), QStringList({u"Remotes (2)"_s, u"  old (1)"_s, u"    topic"_s, u"  team/alice (1)"_s, u"    main"_s}));
}

void TestRefs::bareRepositoryListsItsRefs()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"Commit 1.txt"_s, "changed\n");
    repository.git({u"stash"_s, u"push"_s, u"--quiet"_s});
    const QString bare = newTemporaryDirectory() + u"/server.git"_s;
    repository.git({u"clone"_s, u"--quiet"_s, u"--mirror"_s, u"."_s, bare});
    // A mirror gets the stash's commit but not its log, so give it one.
    TestRepository::at(bare).git({u"update-ref"_s, u"-d"_s, u"refs/stash"_s});
    TestRepository::at(bare).git({u"update-ref"_s, u"--create-reflog"_s, u"-m"_s, u"Kept"_s, u"refs/stash"_s, repository.id(u"stash"_s)});

    AppDriver app({bare});

    QTRY_COMPARE(treeRows(app).value(0), u"Branches (1)"_s);
    QCOMPARE(treeRows(app).last(), u"Stashes (1)"_s);
    QCOMPARE(app.message(), QString());
}

void TestRefs::upstreamStateIsShown()
{
    TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    for (const QString &name : {u"ahead"_s, u"behind"_s, u"diverged"_s, u"gone"_s, u"level"_s}) {
        repository.git({u"branch"_s, name});
        repository.git({u"push"_s, u"--quiet"_s, u"--set-upstream"_s, u"origin"_s, name});
    }
    repository.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"--delete"_s, u"gone"_s});
    repository.git({u"branch"_s, u"--force"_s, u"behind"_s, u"main~2"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"ahead"_s});
    repository.commit(u"Ahead"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"diverged"_s});
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"HEAD~2"_s});
    repository.commit(u"Diverged"_s);

    AppDriver app({repository.path()});

    QTRY_COMPARE(treeRows(app).mid(0, 7),
                 QStringList({u"Branches (6)"_s,
                              u"  ahead (1↑)"_s,
                              u"  behind (2↓)"_s,
                              u"  diverged (1↑ 2↓)"_s,
                              u"  gone (no upstream)"_s,
                              u"  level"_s,
                              u"  main"_s}));
    const QModelIndex diverged = treeRow(app, u"diverged (1↑ 2↓)"_s);
    QCOMPARE(diverged.data(Qt::AccessibleTextRole).toString(), u"diverged, current branch, 1 ahead of and 2 behind origin/diverged"_s);
    const QModelIndex gone = treeRow(app, u"gone (no upstream)"_s);
    QCOMPARE(gone.data(Qt::AccessibleTextRole).toString(), u"gone, its upstream origin/gone no longer exists"_s);
}

void TestRefs::refreshKeepsFoldersOpen()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic/one"_s});
    repository.git({u"tag"_s, u"v1"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(treeRow(app, u"topic"_s).isValid());
    openFolder(app, u"topic"_s);
    openFolder(app, u"Tags (1)"_s);
    click(app, u"one"_s);

    repository.git({u"branch"_s, u"topic/two"_s});
    app.press(Qt::Key_F5);

    QTRY_COMPARE(treeRows(app),
                 QStringList({u"Branches (3)"_s,
                              u"  main"_s,
                              u"  topic"_s,
                              u"    one"_s,
                              u"    two"_s,
                              u"Remotes (0)"_s,
                              u"Tags (1)"_s,
                              u"  v1"_s,
                              u"Stashes (0)"_s}));
    QCOMPARE(tree(app)->currentIndex().data().toString(), u"one"_s);
}

void TestRefs::openingAnotherRepositoryReplacesTheTree()
{
    const TestRepository first = Fixtures::merged();
    TestRepository second(u"second"_s);
    second.commit(u"Only commit"_s);
    AppDriver app({first.path()});
    QTRY_VERIFY(treeRow(app, u"feature"_s).isValid());

    app.openWithPicker(second.path());

    QTRY_COMPARE(treeRows(app).value(0), u"Branches (1)"_s);
    QCOMPARE(labels(app, u"Only commit"_s), u"[current branch main]"_s);
}

void TestRefs::searchNarrowsTheTree()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    repository.git({u"branch"_s, u"topic/Login"_s});
    repository.git({u"branch"_s, u"topic/other"_s});
    repository.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"topic/Login"_s});
    repository.git({u"tag"_s, u"before-login"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(treeRow(app, u"topic"_s).isValid());
    const QStringList before = treeRows(app);
    click(app, u"main"_s);

    app.press(Qt::Key_F3);
    app.press(QKeySequence(u"L,O,G"_s));

    QCOMPARE(treeRows(app),
             QStringList({u"Branches (3)"_s,
                          u"  topic"_s,
                          u"    Login"_s,
                          u"Remotes (1)"_s,
                          u"  origin (2)"_s,
                          u"    topic"_s,
                          u"      Login"_s,
                          u"Tags (1)"_s,
                          u"  before-login"_s}));

    // A folder's name is part of the names in it.
    app.find<QLineEdit>(u"refsSearch"_s)->clear();
    QTest::keyClicks(app.find<QLineEdit>(u"refsSearch"_s), u"topic/o"_s);
    QCOMPARE(treeRows(app), QStringList({u"Branches (3)"_s, u"  topic"_s, u"    other"_s}));

    app.press(Qt::Key_Escape);
    QCOMPARE(treeRows(app), before);
}

void TestRefs::searchSurvivesRefresh()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic/one"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(treeRow(app, u"topic"_s).isValid());
    click(app, u"topic"_s);
    app.press(Qt::Key_F3);
    QTest::keyClicks(app.find<QLineEdit>(u"refsSearch"_s), u"topic"_s);

    repository.git({u"branch"_s, u"topic/two"_s});
    repository.git({u"branch"_s, u"unrelated"_s});
    app.press(Qt::Key_F5);

    QTRY_COMPARE(treeRows(app), QStringList({u"Branches (4)"_s, u"  topic"_s, u"    one"_s, u"    two"_s}));
}

APP_TEST_MAIN(TestRefs)
#include "test_refs.moc"
