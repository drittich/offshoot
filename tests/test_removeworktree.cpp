#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTreeView>

using namespace Qt::StringLiterals;

namespace
{
const QString removeEntry = u"Remove Worktree…"_s;
const QString cleanUpEntry = u"Clean Up Missing Worktrees…"_s;

/// Adds a worktree in the folder @p name beside a new temporary repository.
TestRepository addWorktree(const TestRepository &repository, const QString &name, const QStringList &options)
{
    const QString path = QDir::cleanPath(repository.path(u"../"_s + name));
    repository.git(QStringList{u"worktree"_s, u"add"_s, u"--quiet"_s} + options + QStringList{path});
    return TestRepository::at(path);
}

/// linear() with a clean worktree "linked" on the branch side. Files ending in .ignored are ignored, and the folder build.
struct Repositories {
    TestRepository main;
    TestRepository linked;
};
Repositories withWorktree()
{
    TestRepository main = Fixtures::linear();
    main.write(u".gitignore"_s, "*.ignored\nbuild/\n");
    main.commit(u"Ignore some"_s);
    const TestRepository linked = addWorktree(main, u"linked"_s, {u"-b"_s, u"side"_s});
    return {main, linked};
}

QString worktrees(const TestRepository &repository)
{
    return repository.git({u"worktree"_s, u"list"_s, u"--porcelain"_s});
}

bool showsRow(const AppDriver &app, const QString &text)
{
    const auto *view = app.find<QTreeView>(u"refsTree"_s);
    for (QModelIndex index = view ? view->model()->index(0, 0) : QModelIndex(); index.isValid(); index = view->indexBelow(index)) {
        if (index.data().toString() == text) {
            return true;
        }
    }
    return false;
}

/// Waits for the row in the left panel and opens its menu.
void openMenu(const AppDriver &app, const QString &row)
{
    QTRY_VERIFY(showsRow(app, row));
    QTRY_VERIFY(!app.selectedSubjects().isEmpty() || !app.selectedWorkingRows().isEmpty());
    app.openRefMenu(row);
    QVERIFY(app.shows(u"worktreeMenu"_s));
}

/// Chooses the entry and waits for the confirmation.
void ask(const AppDriver &app, const QString &row, const QString &entry)
{
    openMenu(app, row);
    QVERIFY(app.enabledEntries(u"worktreeMenu"_s).contains(entry));
    app.choose(u"worktreeMenu"_s, entry);
    QTRY_VERIFY(app.shows(u"listConfirmation"_s));
}

/// The confirmation's text, without the lists.
QString confirmation(const AppDriver &app)
{
    QStringList text;
    if (const auto *dialog = app.find(u"listConfirmation"_s)) {
        for (const auto *label : dialog->findChildren<QLabel *>()) {
            text << label->text();
        }
    }
    return text.join(u'\n');
}

QStringList items(const AppDriver &app, const QString &list)
{
    QStringList texts;
    if (const auto *dialog = app.find(u"listConfirmation"_s)) {
        if (const auto *widget = dialog->findChild<QListWidget *>(list)) {
            for (int row = 0; row < widget->count(); ++row) {
                texts << widget->item(row)->text();
            }
        }
    }
    return texts;
}

void confirm(const AppDriver &app)
{
    auto *button = app.find<QPushButton>(u"confirmButton"_s);
    QVERIFY(button);
    button->click();
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

QString explanation(const AppDriver &app)
{
    const auto *box = app.find<QMessageBox>(u"explanation"_s);
    return box ? box->text() : QString();
}
}

#define VERIFY_CONTAINS(text, part) QVERIFY2(QString(text).contains(part), qPrintable(text))

class TestRemoveWorktree : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void removesACleanOne();
    void cancellingChangesNothing_data();
    void cancellingChangesNothing();
    void listsWhatWillBeLost();
    void ignoredFilesAreListedEvenIfNothingElseIsLost();
    void untrackedFilesAreListedWhateverTheConfiguration();
    void nothingIsRemovedIfSomethingChanged_data();
    void nothingIsRemovedIfSomethingChanged();
    void commitsOnNoBranchAreListed();
    void detachedAtACommitThatStays();
    void commitsThatLoseTheirBranchMeanwhile();
    void submodulesAndOtherRepositoriesAreListed();
    void worktreesInsideStopIt();
    void unfinishedMergeIsMentioned();
    void changesSetAsideByARebaseAreMentioned();
    void changesHiddenFromGitAreMentioned();
    void isDisabledForTheMainAndTheOpenOne();
    void lockedIsExplained();
    void brokenIsExplained();
    void pathThatIsNotUtf8();

    void cleanUpRemovesOnlyMissingOnes();
    void cancellingCleanUpChangesNothing();
    void cleanUpListsCommitsOnNoBranch();
    void cleanUpKeepsAFolderThatIsBack_data();
    void cleanUpKeepsAFolderThatIsBack();
    void removingAMissingOneLeavesOthers();
    void cleanUpNeedsAMissingOne();
};

void TestRemoveWorktree::removesACleanOne()
{
    const auto [main, linked] = withWorktree();
    const QString side = main.id(u"side"_s);
    AppDriver app({main.path()});

    ask(app, u"linked: side"_s, removeEntry);
    const QString text = confirmation(app);
    VERIFY_CONTAINS(text, u"Remove the worktree “linked”?"_s);
    VERIFY_CONTAINS(text, linked.path());
    VERIFY_CONTAINS(text, u"The branch “side” and its commits stay."_s);
    VERIFY_CONTAINS(text, u"no uncommitted changes"_s);
    confirm(app);

    QTRY_VERIFY(!showsRow(app, u"linked: side"_s));
    QVERIFY(!QFile::exists(linked.path()));
    QVERIFY(!worktrees(main).contains(u"linked"_s));
    QCOMPARE(main.id(u"side"_s), side);
    QCOMPARE(failure(app), QString());
}

void TestRemoveWorktree::cancellingChangesNothing_data()
{
    QTest::addColumn<int>("key");
    QTest::newRow("Escape") << int(Qt::Key_Escape);
    QTest::newRow("Enter, because Cancel is the default") << int(Qt::Key_Return);
}

void TestRemoveWorktree::cancellingChangesNothing()
{
    QFETCH(const int, key);
    const auto [main, linked] = withWorktree();
    linked.write(u"new.txt"_s, "new\n");
    const QString before = worktrees(main);
    AppDriver app({main.path()});

    ask(app, u"linked: side"_s, removeEntry);
    app.press(QKeySequence(key));

    QTRY_VERIFY(!app.shows(u"listConfirmation"_s));
    app.press(Qt::Key_F5);
    QTRY_VERIFY(showsRow(app, u"linked: side"_s));
    QCOMPARE(worktrees(main), before);
    QVERIFY(QFile::exists(linked.path(u"new.txt"_s)));
}

void TestRemoveWorktree::listsWhatWillBeLost()
{
    const auto [main, linked] = withWorktree();
    linked.write(u"Commit 1.txt"_s, "changed\n");
    linked.write(u"staged.txt"_s, "staged\n");
    linked.git({u"add"_s, u"staged.txt"_s});
    linked.write(u"folder/new.txt"_s, "new\n");
    linked.write(u"notes.ignored"_s, "ignored\n");
    linked.write(u"build/output"_s, "ignored\n");
    AppDriver app({main.path()});

    ask(app, u"linked: side"_s, removeEntry);
    QCOMPARE(items(app, u"uncommittedFiles"_s), QStringList({u"staged.txt"_s, u"Commit 1.txt"_s}));
    QCOMPARE(items(app, u"untrackedFiles"_s), QStringList({u"folder/new.txt"_s}));
    QCOMPARE(items(app, u"ignoredFiles"_s), QStringList({u"build/"_s, u"notes.ignored"_s}));
    VERIFY_CONTAINS(confirmation(app), u"will be lost"_s);
    confirm(app);

    QTRY_VERIFY(!showsRow(app, u"linked: side"_s));
    QVERIFY(!QFile::exists(linked.path()));
    QCOMPARE(failure(app), QString());
}

/// Git deletes these without having to be forced.
void TestRemoveWorktree::ignoredFilesAreListedEvenIfNothingElseIsLost()
{
    const auto [main, linked] = withWorktree();
    linked.write(u"secret.ignored"_s, "ignored\n");
    AppDriver app({main.path()});

    ask(app, u"linked: side"_s, removeEntry);

    QCOMPARE(items(app, u"ignoredFiles"_s), QStringList({u"secret.ignored"_s}));
    QVERIFY(!confirmation(app).contains(u"no uncommitted changes"_s));
}

/// With this setting, Git itself deletes untracked files without having to be forced.
void TestRemoveWorktree::untrackedFilesAreListedWhateverTheConfiguration()
{
    const auto [main, linked] = withWorktree();
    main.git({u"config"_s, u"status.showUntrackedFiles"_s, u"no"_s});
    linked.write(u"new.txt"_s, "new\n");
    AppDriver app({main.path()});

    ask(app, u"linked: side"_s, removeEntry);

    QCOMPARE(items(app, u"untrackedFiles"_s), QStringList({u"new.txt"_s}));
}

void TestRemoveWorktree::nothingIsRemovedIfSomethingChanged_data()
{
    QTest::addColumn<QString>("change");
    for (const char *change : {"listed file", "new file", "tracked file", "file in an ignored folder", "commit", "other branch", "lock", "replaced folder", "inner worktree"}) {
        QTest::newRow(change) << QString::fromLatin1(change);
    }
}

void TestRemoveWorktree::nothingIsRemovedIfSomethingChanged()
{
    QFETCH(const QString, change);
    auto [main, linked] = withWorktree();
    linked.write(u"new.txt"_s, "new\n");
    linked.write(u"build/output"_s, "ignored\n");
    AppDriver app({main.path()});
    ask(app, u"linked: side"_s, removeEntry);

    if (change == u"listed file"_s) {
        linked.write(u"new.txt"_s, "NEW\n");
    } else if (change == u"new file"_s) {
        linked.write(u"newer.txt"_s, "newer\n");
    } else if (change == u"tracked file"_s) {
        linked.write(u"Commit 1.txt"_s, "changed\n");
    } else if (change == u"file in an ignored folder"_s) {
        linked.write(u"build/more"_s, "more\n");
    } else if (change == u"commit"_s) {
        linked.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message"_s, u"Meanwhile"_s});
    } else if (change == u"other branch"_s) {
        linked.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"next"_s});
    } else if (change == u"lock"_s) {
        main.git({u"worktree"_s, u"lock"_s, linked.path()});
    } else if (change == u"replaced folder"_s) {
        const QString copy = newTemporaryDirectory() + u"/copy"_s;
        QCOMPARE(QProcess::execute(u"cp"_s, {u"-a"_s, linked.path(), copy}), 0);
        QVERIFY(QDir(linked.path()).removeRecursively());
        QVERIFY(QDir().rename(copy, linked.path()));
    } else {
        main.git({u"worktree"_s, u"add"_s, u"--quiet"_s, u"-b"_s, u"inner"_s, linked.path(u"build/inner"_s)});
    }
    confirm(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    VERIFY_CONTAINS(failure(app), u"since the confirmation was shown, so nothing was removed"_s);
    VERIFY_CONTAINS(worktrees(main), linked.path());
    QVERIFY(QFile::exists(linked.path(u"new.txt"_s)));
    QVERIFY(QFile::exists(linked.path(u"build/output"_s)));
}

void TestRemoveWorktree::commitsOnNoBranchAreListed()
{
    const TestRepository main = Fixtures::linear();
    TestRepository linked = addWorktree(main, u"look"_s, {u"--detach"_s});
    linked.commit(u"Experiment 1"_s);
    linked.commit(u"Experiment 2"_s);
    const QString first = linked.git({u"rev-parse"_s, u"--short"_s, u"HEAD~1"_s});
    const QString second = linked.git({u"rev-parse"_s, u"--short"_s, u"HEAD"_s});
    AppDriver app({main.path()});

    ask(app, u"look: "_s + second, removeEntry);

    VERIFY_CONTAINS(confirmation(app), u"2 commits are on no branch or tag, and will be lost"_s);
    QCOMPARE(items(app, u"lostCommits"_s), QStringList({second + u" Experiment 2"_s, first + u" Experiment 1"_s}));
}

void TestRemoveWorktree::detachedAtACommitThatStays()
{
    const TestRepository main = Fixtures::linear();
    addWorktree(main, u"look"_s, {u"--detach"_s});
    AppDriver app({main.path()});

    ask(app, u"look: "_s + main.git({u"rev-parse"_s, u"--short"_s, u"HEAD"_s}), removeEntry);

    VERIFY_CONTAINS(confirmation(app), u"All its commits stay, because they are on a branch or tag."_s);
    QCOMPARE(items(app, u"lostCommits"_s), QStringList());
}

void TestRemoveWorktree::commitsThatLoseTheirBranchMeanwhile()
{
    const TestRepository main = Fixtures::linear();
    TestRepository linked = addWorktree(main, u"look"_s, {u"--detach"_s});
    const QString commit = linked.commit(u"Experiment"_s);
    main.git({u"branch"_s, u"keeper"_s, commit});
    AppDriver app({main.path()});
    ask(app, u"look: "_s + linked.git({u"rev-parse"_s, u"--short"_s, u"HEAD"_s}), removeEntry);

    main.git({u"branch"_s, u"--quiet"_s, u"-D"_s, u"keeper"_s});
    confirm(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY(QFile::exists(linked.path(u"Experiment.txt"_s)));
}

void TestRemoveWorktree::submodulesAndOtherRepositoriesAreListed()
{
    auto [main, linked] = withWorktree();
    const TestRepository source = Fixtures::linear();
    linked.git({u"-c"_s, u"protocol.file.allow=always"_s, u"submodule"_s, u"--quiet"_s, u"add"_s, source.path(), u"module"_s});
    linked.commit(u"Add submodule"_s);
    linked.git({u"init"_s, u"--quiet"_s, u"build/cloned"_s});
    QCOMPARE(linked.git({u"status"_s, u"--porcelain"_s}), QString());
    AppDriver app({main.path()});

    ask(app, u"linked: side"_s, removeEntry);
    QCOMPARE(items(app, u"repositories"_s), QStringList({u"build/cloned"_s, u"module"_s}));
    confirm(app);

    QTRY_VERIFY(!showsRow(app, u"linked: side"_s));
    QVERIFY(!QFile::exists(linked.path()));
    QCOMPARE(failure(app), QString());
}

/// Git would delete the inner one's files without a word.
void TestRemoveWorktree::worktreesInsideStopIt()
{
    const auto [main, linked] = withWorktree();
    main.git({u"worktree"_s, u"add"_s, u"--quiet"_s, u"-b"_s, u"inner"_s, linked.path(u"build/inner"_s)});
    AppDriver app({main.path()});

    openMenu(app, u"linked: side"_s);
    app.choose(u"worktreeMenu"_s, removeEntry);

    QTRY_VERIFY(!explanation(app).isEmpty());
    VERIFY_CONTAINS(explanation(app), linked.path(u"build/inner"_s));
    QVERIFY(QFile::exists(linked.path(u"build/inner/Commit 1.txt"_s)));
}

void TestRemoveWorktree::unfinishedMergeIsMentioned()
{
    const TestRepository main = Fixtures::conflicting();
    const TestRepository linked = addWorktree(main, u"linked"_s, {u"-b"_s, u"side"_s});
    linked.git({u"merge"_s, u"--quiet"_s, u"--no-commit"_s, u"--strategy=ours"_s, u"topic"_s});
    QCOMPARE(linked.git({u"status"_s, u"--porcelain"_s}), QString());
    AppDriver app({main.path()});

    ask(app, u"linked: side"_s, removeEntry);

    VERIFY_CONTAINS(confirmation(app), u"is unfinished there"_s);
}

void TestRemoveWorktree::changesSetAsideByARebaseAreMentioned()
{
    const TestRepository main = Fixtures::conflicting();
    const TestRepository linked = addWorktree(main, u"linked"_s, {u"-b"_s, u"side"_s});
    linked.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"topic"_s});
    linked.write(u"Base.txt"_s, "set aside\n");
    // It stops at the conflict, so it is allowed to fail.
    linked.git({u"-c"_s, u"alias.try=!git rebase --autostash main || true"_s, u"try"_s});
    AppDriver app({main.path()});

    ask(app, u"linked: "_s + linked.git({u"rev-parse"_s, u"--short"_s, u"HEAD"_s}), removeEntry);

    VERIFY_CONTAINS(confirmation(app), u"is unfinished there"_s);
    VERIFY_CONTAINS(confirmation(app), u"The uncommitted changes that Git set aside when that began will be lost."_s);
}

void TestRemoveWorktree::changesHiddenFromGitAreMentioned()
{
    const auto [main, linked] = withWorktree();
    linked.git({u"update-index"_s, u"--assume-unchanged"_s, u"Commit 1.txt"_s});
    linked.write(u"Commit 1.txt"_s, "hidden change\n");
    AppDriver app({main.path()});

    ask(app, u"linked: side"_s, removeEntry);

    QCOMPARE(items(app, u"uncheckedFiles"_s), QStringList({u"Commit 1.txt"_s}));
}

void TestRemoveWorktree::isDisabledForTheMainAndTheOpenOne()
{
    const auto [main, linked] = withWorktree();
    addWorktree(main, u"other"_s, {u"-b"_s, u"more"_s});
    AppDriver app({linked.path()});

    openMenu(app, u"project: main (main worktree)"_s);
    VERIFY_CONTAINS(app.disabledEntries(u"worktreeMenu"_s).join(u'\n'), removeEntry);
    QTest::keyClick(QApplication::activePopupWidget(), Qt::Key_Escape);
    openMenu(app, u"linked: side"_s);
    VERIFY_CONTAINS(app.disabledEntries(u"worktreeMenu"_s).join(u'\n'), removeEntry);
    QTest::keyClick(QApplication::activePopupWidget(), Qt::Key_Escape);
    openMenu(app, u"other: more"_s);
    VERIFY_CONTAINS(app.enabledEntries(u"worktreeMenu"_s).join(u'\n'), removeEntry);
}

void TestRemoveWorktree::lockedIsExplained()
{
    const auto [main, linked] = withWorktree();
    main.git({u"worktree"_s, u"lock"_s, u"--reason"_s, u"On the <b>USB</b> drive"_s, linked.path()});
    AppDriver app({main.path()});

    openMenu(app, u"linked: side (locked)"_s);
    app.choose(u"worktreeMenu"_s, removeEntry);

    QTRY_VERIFY(!explanation(app).isEmpty());
    VERIFY_CONTAINS(explanation(app), u"locked"_s);
    VERIFY_CONTAINS(explanation(app), u"On the <b>USB</b> drive"_s);
    QCOMPARE(app.find<QMessageBox>(u"explanation"_s)->textFormat(), Qt::PlainText);
    QVERIFY(QFile::exists(linked.path(u"Commit 1.txt"_s)));
}

void TestRemoveWorktree::brokenIsExplained()
{
    const auto [main, linked] = withWorktree();
    QVERIFY(QFile::remove(linked.path(u".git"_s)));
    AppDriver app({main.path()});

    openMenu(app, u"linked: side (broken)"_s);
    QVERIFY(app.disabledEntries(u"worktreeMenu"_s).contains(cleanUpEntry));
    app.choose(u"worktreeMenu"_s, removeEntry);

    QTRY_VERIFY(!explanation(app).isEmpty());
    VERIFY_CONTAINS(explanation(app), u"git worktree repair"_s);
    VERIFY_CONTAINS(worktrees(main), linked.path());
}

void TestRemoveWorktree::pathThatIsNotUtf8()
{
    const TestRepository main = Fixtures::linear();
    // Such a name can only be made by a shell.
    main.git({u"-c"_s, u"alias.latin=!git worktree add --quiet -b side \"../$(printf 'z\\351')\" && echo new > \"../$(printf 'z\\351')/new.txt\""_s, u"latin"_s});
    AppDriver app({main.path()});

    ask(app, u"z\\xe9: side"_s, removeEntry);
    VERIFY_CONTAINS(confirmation(app), u"/z\\xe9"_s);
    QCOMPARE(items(app, u"untrackedFiles"_s), QStringList({u"new.txt"_s}));
    confirm(app);

    QTRY_VERIFY(!showsRow(app, u"z\\xe9: side"_s));
    QCOMPARE(failure(app), QString());
    QCOMPARE(worktrees(main).count(u"worktree "_s), 1);
    QCOMPARE(QDir(main.path(u".."_s)).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot), QStringList({u"project"_s}));
}

void TestRemoveWorktree::cleanUpRemovesOnlyMissingOnes()
{
    const TestRepository main = Fixtures::linear();
    const TestRepository broken = addWorktree(main, u"broken"_s, {u"-b"_s, u"b1"_s});
    const TestRepository gone = addWorktree(main, u"gone"_s, {u"-b"_s, u"b2"_s});
    const TestRepository gone2 = addWorktree(main, u"gone2"_s, {u"-b"_s, u"b3"_s});
    const TestRepository kept = addWorktree(main, u"kept"_s, {u"-b"_s, u"b4"_s});
    const TestRepository later = addWorktree(main, u"later"_s, {u"-b"_s, u"b5"_s});
    const TestRepository locked = addWorktree(main, u"locked"_s, {u"-b"_s, u"b6"_s});
    main.git({u"worktree"_s, u"lock"_s, locked.path()});
    QVERIFY(QFile::remove(broken.path(u".git"_s)));
    for (const TestRepository &missing : {gone, gone2, locked}) {
        QVERIFY(QDir(missing.path()).removeRecursively());
    }
    AppDriver app({main.path()});

    ask(app, u"kept: b4"_s, cleanUpEntry);
    QCOMPARE(items(app, u"missingWorktrees"_s), QStringList({u"%1 (branch b2)"_s.arg(gone.path()), u"%1 (branch b3)"_s.arg(gone2.path())}));
    VERIFY_CONTAINS(confirmation(app), u"Branches and their commits stay."_s);
    // Not confirmed, so it has to stay even though it is missing by now.
    QVERIFY(QDir(later.path()).removeRecursively());
    confirm(app);

    QTRY_VERIFY(!showsRow(app, u"gone: b2 (folder missing)"_s));
    QCOMPARE(failure(app), QString());
    const QString left = worktrees(main);
    QVERIFY(!left.contains(gone.path()));
    for (const TestRepository &other : {broken, kept, later, locked}) {
        VERIFY_CONTAINS(left, other.path());
    }
    QVERIFY(QFile::exists(broken.path(u"Commit 1.txt"_s)));
    QVERIFY(!main.id(u"b2"_s).isEmpty());
}

void TestRemoveWorktree::cancellingCleanUpChangesNothing()
{
    const auto [main, linked] = withWorktree();
    QVERIFY(QDir(linked.path()).removeRecursively());
    const QString before = worktrees(main);
    AppDriver app({main.path()});

    ask(app, u"linked: side (folder missing)"_s, cleanUpEntry);
    app.press(Qt::Key_Return);

    QTRY_VERIFY(!app.shows(u"listConfirmation"_s));
    QCOMPARE(worktrees(main), before);
}

void TestRemoveWorktree::cleanUpListsCommitsOnNoBranch()
{
    const TestRepository main = Fixtures::linear();
    TestRepository linked = addWorktree(main, u"look"_s, {u"--detach"_s});
    linked.commit(u"Experiment"_s);
    const QString id = linked.git({u"rev-parse"_s, u"--short"_s, u"HEAD"_s});
    QVERIFY(QDir(linked.path()).removeRecursively());
    AppDriver app({main.path()});

    ask(app, u"look: %1 (folder missing)"_s.arg(id), cleanUpEntry);

    QCOMPARE(items(app, u"missingWorktrees"_s), QStringList({u"%1 (detached at %2)"_s.arg(linked.path(), id)}));
    QCOMPARE(items(app, u"lostCommits"_s), QStringList({id + u" Experiment"_s}));
}

void TestRemoveWorktree::cleanUpKeepsAFolderThatIsBack_data()
{
    QTest::addColumn<bool>("atTheLastInstant");
    QTest::newRow("before confirming") << false;
    QTest::newRow("just as git starts") << true;
}

void TestRemoveWorktree::cleanUpKeepsAFolderThatIsBack()
{
    QFETCH(const bool, atTheLastInstant);
    const auto [main, linked] = withWorktree();
    const QString away = newTemporaryDirectory() + u"/away"_s;
    QVERIFY(QDir().rename(linked.path(), away));
    AppDriver app({main.path()});
    ask(app, u"linked: side (folder missing)"_s, cleanUpEntry);

    const QByteArray path = qgetenv("PATH");
    if (atTheLastInstant) {
        // Another program, such as one that mounts a drive, that is quicker than git.
        const TestRepository stubs = TestRepository::at(newTemporaryDirectory());
        stubs.write(u"git"_s,
                    "#!/bin/sh\nPATH='" + path + "'\ncase \"$*\" in *'worktree remove'*) mv '" + away.toUtf8() + "' '" + linked.path().toUtf8()
                        + "';; esac\nexec git \"$@\"\n");
        QVERIFY(QFile::setPermissions(stubs.path(u"git"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", QByteArray(stubs.path().toUtf8() + ':' + path));
    } else {
        QVERIFY(QDir().rename(away, linked.path()));
    }
    confirm(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    qputenv("PATH", path);
    QVERIFY(QFile::exists(linked.path(u"Commit 1.txt"_s)));
    VERIFY_CONTAINS(worktrees(main), linked.path());
    QVERIFY(!worktrees(main).contains(u"prunable"_s));
}

void TestRemoveWorktree::removingAMissingOneLeavesOthers()
{
    const TestRepository main = Fixtures::linear();
    const TestRepository gone = addWorktree(main, u"gone"_s, {u"-b"_s, u"b1"_s});
    const TestRepository gone2 = addWorktree(main, u"gone2"_s, {u"-b"_s, u"b2"_s});
    QVERIFY(QDir(gone.path()).removeRecursively());
    QVERIFY(QDir(gone2.path()).removeRecursively());
    AppDriver app({main.path()});

    ask(app, u"gone2: b2 (folder missing)"_s, removeEntry);
    QCOMPARE(items(app, u"missingWorktrees"_s), QStringList({u"%1 (branch b2)"_s.arg(gone2.path())}));
    confirm(app);

    QTRY_VERIFY(!showsRow(app, u"gone2: b2 (folder missing)"_s));
    VERIFY_CONTAINS(worktrees(main), gone.path());
}

void TestRemoveWorktree::cleanUpNeedsAMissingOne()
{
    const auto [main, linked] = withWorktree();
    AppDriver app({main.path()});
    QTRY_VERIFY(showsRow(app, u"linked: side"_s));
    QAction *cleanUp = app.menuItem(u"Commands"_s, cleanUpEntry);
    QVERIFY(cleanUp && !cleanUp->isEnabled());

    QVERIFY(QDir(linked.path()).removeRecursively());
    app.press(Qt::Key_F5);

    QTRY_VERIFY(cleanUp->isEnabled());
    main.git({u"worktree"_s, u"lock"_s, linked.path()});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(!cleanUp->isEnabled());
}

APP_TEST_MAIN(TestRemoveWorktree)
#include "test_removeworktree.moc"
