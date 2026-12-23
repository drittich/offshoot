#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>
#include <QDir>
#include <QLineEdit>
#include <QTreeView>

using namespace Qt::StringLiterals;

namespace
{
/// The rows of the left panel's Worktrees section that the user can see, starting with its heading.
QModelIndexList sectionRows(const AppDriver &app)
{
    QModelIndexList rows;
    const auto *view = app.find<QTreeView>(u"refsTree"_s);
    for (QModelIndex index = view ? view->model()->index(0, 0) : QModelIndex(); index.isValid(); index = view->indexBelow(index)) {
        const QModelIndex section = index.parent().isValid() ? index.parent() : index;
        if (section.data().toString().startsWith(u"Worktrees"_s) && !view->isRowHidden(index.row(), index.parent())) {
            rows << index;
        }
    }
    return rows;
}

QStringList section(const AppDriver &app)
{
    QStringList texts;
    const QModelIndexList rows = sectionRows(app);
    for (const QModelIndex &row : rows) {
        texts << row.data().toString();
    }
    return texts;
}

QVariant data(const AppDriver &app, const QString &text, int role)
{
    const QModelIndexList rows = sectionRows(app);
    for (const QModelIndex &row : rows) {
        if (row.data().toString() == text) {
            return row.data(role);
        }
    }
    return u"no such row"_s;
}

QString accessibleText(const AppDriver &app, const QString &text)
{
    return data(app, text, Qt::AccessibleTextRole).toString();
}

QString toolTip(const AppDriver &app, const QString &text)
{
    return data(app, text, Qt::ToolTipRole).toString();
}

bool isBold(const AppDriver &app, const QString &text)
{
    return data(app, text, Qt::FontRole).value<QFont>().bold();
}

/// Whether the panel has been filled, with or without worktrees.
bool isLoaded(const AppDriver &app)
{
    const auto *view = app.find<QTreeView>(u"refsTree"_s);
    return view && view->model()->rowCount() > 0;
}

/// Adds a worktree in the folder @p name beside a new temporary repository, and returns its path.
QString addWorktree(const TestRepository &repository, const QString &name, const QStringList &options, const QString &commit = {})
{
    const QString path = QDir::cleanPath(repository.path(u"../"_s + name));
    repository.git(QStringList{u"worktree"_s, u"add"_s, u"--quiet"_s} + options + QStringList{path} + (commit.isEmpty() ? QStringList() : QStringList{commit}));
    return path;
}
}

class TestWorktrees : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void listsFoldersAndBranches();
    void marksTheOpenOne();
    void marksAnOpenOneWhoseFolderIsElsewhere();
    void repositoryWithoutLinkedWorktreesHasNoSection();
    void detachedHeadShowsItsCommit();
    void branchWithoutCommits();
    void marksLockedAndMissing();
    void selectingSelectsTheCommit();
    void selectingACommitThatOnlyAWorktreeHas();
    void followsTheSearch();
    void refreshFollowsTheCommandLine();
    void bareRepository();
    void unusualPaths();
    void worktreesHaveNoBranchCommands();
};

void TestWorktrees::listsFoldersAndBranches()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();

    AppDriver app({repositories.main.path()});

    QTRY_COMPARE(section(app), QStringList({u"Worktrees (2)"_s, u"project: main (main worktree)"_s, u"linked: side"_s}));
    QCOMPARE(toolTip(app, u"linked: side"_s).section(u'\n', 0, 0), repositories.linked.path());
    QCOMPARE(app.message(), QString());
}

void TestWorktrees::marksTheOpenOne()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    const QString mainRow = u"project: main (main worktree)"_s;
    AppDriver app({repositories.main.path()});
    QTRY_COMPARE(section(app).size(), 3);
    QVERIFY(isBold(app, mainRow));
    QVERIFY(!isBold(app, u"linked: side"_s));
    QCOMPARE(accessibleText(app, mainRow), u"project, on main, main worktree, open in this window"_s);
    QCOMPARE(accessibleText(app, u"linked: side"_s), u"linked, on side"_s);

    app.openWithPicker(repositories.linked.path());

    QTRY_VERIFY(isBold(app, u"linked: side"_s));
    QVERIFY(!isBold(app, mainRow));
    QCOMPARE(accessibleText(app, u"linked: side"_s), u"linked, on side, open in this window"_s);
}

/// Git then gives the path of the Git directory for the main worktree, as it also does in a submodule.
void TestWorktrees::marksAnOpenOneWhoseFolderIsElsewhere()
{
    const TestRepository repository = Fixtures::linear();
    const QString gitDirectory = newTemporaryDirectory() + u"/separate"_s;
    repository.git({u"init"_s, u"--quiet"_s, u"--separate-git-dir"_s, gitDirectory});
    addWorktree(repository, u"linked"_s, {u"-b"_s, u"side"_s});

    AppDriver app({repository.path()});

    const QString row = u"project: main (main worktree)"_s;
    QTRY_COMPARE(section(app).value(1), row);
    QVERIFY(isBold(app, row));
    QCOMPARE(toolTip(app, row).section(u'\n', 0, 0), repository.path());
}

void TestWorktrees::repositoryWithoutLinkedWorktreesHasNoSection()
{
    const TestRepository repository = Fixtures::linear();

    AppDriver app({repository.path()});

    QTRY_VERIFY(isLoaded(app));
    QCOMPARE(section(app), QStringList());
}

void TestWorktrees::detachedHeadShowsItsCommit()
{
    const TestRepository repository = Fixtures::linear();
    addWorktree(repository, u"look"_s, {u"--detach"_s});
    addWorktree(repository, u"older"_s, {u"--detach"_s}, u"HEAD~1"_s);
    const QString newest = repository.git({u"rev-parse"_s, u"--short"_s, u"HEAD"_s});
    const QString older = repository.git({u"rev-parse"_s, u"--short"_s, u"HEAD~1"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(section(app).mid(2), QStringList({u"look: "_s + newest, u"older: "_s + older}));
    QCOMPARE(accessibleText(app, u"look: "_s + newest), u"look, detached at "_s + newest);
}

void TestWorktrees::branchWithoutCommits()
{
    const TestRepository repository = Fixtures::linear();
    addWorktree(repository, u"fresh"_s, {u"--orphan"_s, u"-b"_s, u"unborn"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(section(app).value(2), u"fresh: unborn"_s);
    QTRY_COMPARE(app.subjects().size(), 3);
    app.clickCommit(u"Commit 2"_s);

    app.clickRef(u"fresh: unborn"_s);

    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
    QCOMPARE(app.message(), QString());
}

void TestWorktrees::marksLockedAndMissing()
{
    const TestRepository repository = Fixtures::linear();
    const QString both = addWorktree(repository, u"both"_s, {u"-b"_s, u"b1"_s});
    const QString broken = addWorktree(repository, u"broken"_s, {u"-b"_s, u"b2"_s});
    const QString gone = addWorktree(repository, u"gone"_s, {u"-b"_s, u"b3"_s});
    const QString kept = addWorktree(repository, u"kept"_s, {u"-b"_s, u"b4"_s});
    repository.git({u"worktree"_s, u"lock"_s, u"--reason"_s, u"On the <b>USB</b> drive"_s, both});
    repository.git({u"worktree"_s, u"lock"_s, kept});
    QVERIFY(QDir(both).removeRecursively());
    QVERIFY(QDir(gone).removeRecursively());
    QVERIFY(QFile::remove(broken + u"/.git"_s));

    AppDriver app({repository.path()});

    QTRY_COMPARE(section(app).mid(2),
                 QStringList({u"both: b1 (locked, folder missing)"_s, u"broken: b2 (broken)"_s, u"gone: b3 (folder missing)"_s, u"kept: b4 (locked)"_s}));
    QCOMPARE(accessibleText(app, u"both: b1 (locked, folder missing)"_s), u"both, on b1, locked: On the <b>USB</b> drive, folder missing"_s);
    QCOMPARE(accessibleText(app, u"kept: b4 (locked)"_s), u"kept, on b4, locked"_s);
    // The reason is shown as it was written, not as formatted text.
    const QString reason = toolTip(app, u"both: b1 (locked, folder missing)"_s);
    QVERIFY2(reason.contains(u"locked: On the <b>USB</b> drive"_s) && !Qt::mightBeRichText(reason), qPrintable(reason));
    QVERIFY(toolTip(app, u"gone: b3 (folder missing)"_s).startsWith(gone));
}

void TestWorktrees::selectingSelectsTheCommit()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    QTRY_COMPARE(app.subjects().size(), 4);
    QTRY_COMPARE(section(app).size(), 3);

    app.clickRef(u"linked: side"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Side work"_s}));
    app.press(Qt::Key_Up);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
}

void TestWorktrees::selectingACommitThatOnlyAWorktreeHas()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"Commit 1.txt"_s, "stashed\n");
    repository.git({u"stash"_s, u"push"_s, u"--quiet"_s});
    TestRepository linked = TestRepository::at(addWorktree(repository, u"look"_s, {u"--detach"_s}));
    linked.commit(u"Experiment"_s);
    AppDriver app({repository.path()});
    // The stash isn't part of the history, although a ref leads to it.
    QTRY_COMPARE(app.subjects(), QStringList({u"Experiment"_s, u"Commit 3"_s, u"Commit 2"_s, u"Commit 1"_s}));
    QTRY_COMPARE(section(app).size(), 3);

    app.clickRef(section(app).last());

    QCOMPARE(app.selectedSubjects(), QStringList({u"Experiment"_s}));
    QCOMPARE(app.message(), QString());
}

void TestWorktrees::followsTheSearch()
{
    const TestRepository repository = Fixtures::linear();
    addWorktree(repository, u"first"_s, {u"-b"_s, u"topic/Login"_s});
    addWorktree(repository, u"login-again"_s, {u"-b"_s, u"other"_s});
    addWorktree(repository, u"third"_s, {u"-b"_s, u"more"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(section(app).size(), 5);
    const QStringList all = section(app);
    auto *search = app.find<QLineEdit>(u"refsSearch"_s);

    QTest::keyClicks(search, u"login"_s);
    QCOMPARE(section(app), QStringList({u"Worktrees (4)"_s, u"first: topic/Login"_s, u"login-again: other"_s}));

    search->clear();
    QCOMPARE(section(app), all);
    QTest::keyClicks(search, u"nothing"_s);
    QCOMPARE(section(app), QStringList());
}

void TestWorktrees::refreshFollowsTheCommandLine()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_VERIFY(isLoaded(app));

    const QString path = addWorktree(repository, u"linked"_s, {u"-b"_s, u"side"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(section(app), QStringList({u"Worktrees (2)"_s, u"project: main (main worktree)"_s, u"linked: side"_s}));

    app.clickRef(u"linked: side"_s);
    TestRepository::at(path).git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"next"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(section(app).value(2), u"linked: next"_s);
    QCOMPARE(app.find<QTreeView>(u"refsTree"_s)->currentIndex().data().toString(), u"linked: next"_s);

    repository.git({u"worktree"_s, u"remove"_s, path});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(section(app), QStringList());
}

void TestWorktrees::bareRepository()
{
    const TestRepository source = Fixtures::linear();
    const QString bare = newTemporaryDirectory() + u"/server.git"_s;
    source.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, bare});
    AppDriver app({bare});
    QTRY_VERIFY(isLoaded(app));
    QCOMPARE(section(app), QStringList());

    const QString path = addWorktree(TestRepository::at(bare), u"linked"_s, {u"-b"_s, u"side"_s});
    app.press(Qt::Key_F5);

    const QString bareRow = u"server.git: bare (main worktree)"_s;
    QTRY_COMPARE(section(app), QStringList({u"Worktrees (2)"_s, bareRow, u"linked: side"_s}));
    QVERIFY(isBold(app, bareRow));
    QCOMPARE(accessibleText(app, bareRow), u"server.git, bare, main worktree, open in this window"_s);

    app.openWithPicker(path);
    QTRY_VERIFY(isBold(app, u"linked: side"_s));
    QVERIFY(!isBold(app, bareRow));
}

void TestWorktrees::unusualPaths()
{
    const TestRepository repository = Fixtures::linear();
    addWorktree(repository, u"a b & é"_s, {u"-b"_s, u"b1"_s});
    addWorktree(repository, u"line\nlocked"_s, {u"-b"_s, u"b2"_s});
    const QString markup = addWorktree(repository, u"q <i>x<i>"_s, {u"-b"_s, u"b3"_s});
    // A name that isn't valid UTF-8 can only be made by a shell.
    repository.git({u"-c"_s, u"alias.latin=!git worktree add --quiet -b b4 \"../$(printf 'z\\351')\""_s, u"latin"_s});

    AppDriver app({repository.path()});

    // Git sorts them by path.
    QTRY_COMPARE(section(app).size(), 6);
    QStringList rows = section(app).mid(2);
    rows.sort();
    QCOMPARE(rows,
             QStringList({u"a b & é: b1"_s, u"line\\nlocked: b2"_s, u"q <i>x<i>: b3"_s, u"z\\xe9: b4"_s}));
    QVERIFY(toolTip(app, u"q <i>x<i>: b3"_s).contains(markup.toHtmlEscaped()));
    // The folder with the name that isn't UTF-8 is there, so it isn't taken for a missing one.
    QCOMPARE(accessibleText(app, u"z\\xe9: b4"_s), u"z\\xe9, on b4"_s);
}

/// The panel's commands are about refs, so none of them may act on the worktree's branch by mistake.
void TestWorktrees::worktreesHaveNoBranchCommands()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    QTRY_COMPARE(section(app).size(), 3);

    app.clickRef(u"linked: side"_s);
    app.press(Qt::Key_F2);
    app.press(Qt::Key_Delete);
    QVERIFY(!QApplication::activeModalWidget());
    app.openRefMenu(u"linked: side"_s);
    QVERIFY(!QApplication::activePopupWidget());
}

APP_TEST_MAIN(TestWorktrees)
#include "test_worktrees.moc"
