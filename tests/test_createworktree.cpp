#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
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

void click(const AppDriver &app, const QString &button)
{
    auto *found = app.find<QAbstractButton>(button);
    QVERIFY2(found, qPrintable(button));
    QVERIFY2(found->isEnabled(), qPrintable(button));
    found->click();
}

bool isChecked(const AppDriver &app, const QString &button)
{
    const auto *found = app.find<QAbstractButton>(button);
    return found && found->isChecked();
}

bool canCreate(const AppDriver &app)
{
    const auto *button = app.find<QAbstractButton>(u"acceptButton"_s);
    return button && button->isEnabled();
}

QString problem(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"worktreeProblem"_s);
    return label ? label->text() : QString();
}

QString folder(const AppDriver &app)
{
    const auto *edit = app.find<QLineEdit>(u"worktreeFolder"_s);
    return edit ? edit->text() : QString();
}

/// Replaces a field's text by typing.
void type(const AppDriver &app, const QString &field, const QString &text)
{
    auto *edit = app.find<QLineEdit>(field);
    QVERIFY2(edit, qPrintable(field));
    edit->setFocus();
    edit->selectAll();
    QTest::keyClick(edit, Qt::Key_Delete);
    QTest::keyClicks(edit, text);
}

/// The path of a folder beside the repository's.
QString beside(const TestRepository &repository, const QString &name)
{
    return QFileInfo(repository.path()).path() + u'/' + name;
}

QString failure(const AppDriver &app)
{
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return output ? output->toPlainText() : QString();
}

QString currentBranch(const QString &path)
{
    return TestRepository::at(path).git({u"branch"_s, u"--show-current"_s});
}

/// The number of worktrees, including the main one.
qsizetype worktreeCount(const TestRepository &repository)
{
    return repository.git({u"worktree"_s, u"list"_s}).split(u'\n').size();
}

void openFromPanel(const AppDriver &app, const QString &ref)
{
    app.openRefMenu(ref);
    app.choose(u"refMenu"_s, u"Create Worktree…"_s);
    QTRY_VERIFY(app.shows(u"createWorktreeDialog"_s));
}

void openFromCommit(const AppDriver &app, const QString &subject)
{
    QTRY_VERIFY(app.subjects().contains(subject));
    // The dialog needs to know the branches.
    QTRY_VERIFY(lists(app, u"main"_s));
    app.openCommitMenu(subject);
    app.choose(u"commitMenu"_s, u"Create Worktree…"_s);
    QTRY_VERIFY(app.shows(u"createWorktreeDialog"_s));
}

/// linear() with a branch "topic" at "Commit 2" that only the remote origin has.
TestRepository withRemoteBranch()
{
    const TestRepository repository = Fixtures::linear();
    const QString remote = newTemporaryDirectory();
    repository.git({u"init"_s, u"--quiet"_s, u"--bare"_s, remote});
    repository.git({u"remote"_s, u"add"_s, u"origin"_s, remote});
    repository.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"HEAD~1:refs/heads/topic"_s});
    return repository;
}

/// From now on, git can't write any file of a new worktree.
void breakCheckouts(const TestRepository &repository)
{
    repository.write(u".git/info/attributes"_s, "* filter=broken\n");
    repository.git({u"config"_s, u"filter.broken.smudge"_s, u"false"_s});
    repository.git({u"config"_s, u"filter.broken.required"_s, u"true"_s});
}
}

class TestCreateWorktree : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void checksOutAnExistingBranchAndLeavesThisWorktreeAlone();
    void createsANewBranchAndOpensTheWorktree();
    void newBranchFromARemoteOne_data();
    void newBranchFromARemoteOne();
    void remoteBranchWithALocalOneOffersThat();
    void detachesHead();
    void worktreesSectionOffersIt_data();
    void worktreesSectionOffersIt();
    void explainsABranchInUse_data();
    void explainsABranchInUse();
    void explainsABranchName_data();
    void explainsABranchName();
    void explainsAFolder_data();
    void explainsAFolder();
    void suggestsAFreeFolderBesideTheMainWorktree();
    void suggestsAFolderForABareRepository();
    void picksTheFolderToPutItIn();
    void cancellingCreatesNothing();
    void noCommitsMeansNoWorktree();
    void failureSaysThatTheBranchWasCreated();
    void failingHookSaysThatTheWorktreeWasCreated();
    void failureForAnExistingBranchLeavesNothing();
};

void TestCreateWorktree::checksOutAnExistingBranchAndLeavesThisWorktreeAlone()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic/one"_s, u"HEAD~1"_s});
    // Git would prefer the tag if it only got the name.
    repository.git({u"tag"_s, u"topic/one"_s, u"HEAD~2"_s});
    repository.write(u"Commit 1.txt"_s, "changed\n");
    repository.write(u"staged.txt"_s, "staged\n");
    repository.git({u"add"_s, u"staged.txt"_s});
    repository.write(u"untracked.txt"_s, "untracked\n");
    const QString status = repository.git({u"status"_s, u"--porcelain"_s});
    const QString head = repository.id();
    AppDriver app({repository.path()});
    QTRY_VERIFY(lists(app, u"topic/one"_s) || lists(app, u"one"_s));

    app.openCommitMenu(u"Commit 2"_s);
    app.choose(u"commitMenu"_s, u"Create Worktree…"_s);
    QTRY_VERIFY(app.shows(u"createWorktreeDialog"_s));
    click(app, u"useExisting"_s);
    QCOMPARE(app.find<QComboBox>(u"existingBranch"_s)->currentText(), u"topic/one"_s);
    const QString path = beside(repository, u"project-topic-one"_s);
    QCOMPARE(folder(app), path);
    click(app, u"acceptButton"_s);

    QTRY_VERIFY2(app.message().contains(path), qPrintable(app.message()));
    QCOMPARE(currentBranch(path), u"topic/one"_s);
    QCOMPARE(TestRepository::at(path).id(), repository.id(u"refs/heads/topic/one"_s));
    QCOMPARE(repository.git({u"status"_s, u"--porcelain"_s}), status);
    QCOMPARE(repository.id(), head);
    QCOMPARE(currentBranch(repository.path()), u"main"_s);
    QTRY_VERIFY(lists(app, u"project-topic-one: topic/one"_s));
    QVERIFY(app.title().startsWith(u"project (main)"_s));
}

void TestCreateWorktree::createsANewBranchAndOpensTheWorktree()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic"_s, u"HEAD~1"_s});
    // These must not add an upstream to a branch that the dialog says nothing about.
    repository.git({u"config"_s, u"branch.autoSetupMerge"_s, u"always"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(lists(app, u"topic"_s));

    openFromPanel(app, u"topic"_s);
    QVERIFY(isChecked(app, u"useExisting"_s));
    QVERIFY(!isChecked(app, u"openWorktree"_s));
    click(app, u"createNew"_s);
    type(app, u"branchName"_s, u"fix/login"_s);
    const QString path = beside(repository, u"project-fix-login"_s);
    QCOMPARE(folder(app), path);
    click(app, u"openWorktree"_s);
    click(app, u"acceptButton"_s);

    QTRY_VERIFY2(app.title().startsWith(u"project-fix-login (fix/login)"_s), qPrintable(app.title()));
    QCOMPARE(TestRepository::at(path).id(), repository.id(u"topic"_s));
    QCOMPARE(repository.git({u"for-each-ref"_s, u"--format=%(upstream)"_s, u"refs/heads/fix/login"_s}), QString());
    QCOMPARE(currentBranch(repository.path()), u"main"_s);
}

void TestCreateWorktree::newBranchFromARemoteOne_data()
{
    QTest::addColumn<bool>("tracks");
    QTest::newRow("tracking") << true;
    QTest::newRow("not tracking") << false;
}

void TestCreateWorktree::newBranchFromARemoteOne()
{
    QFETCH(const bool, tracks);
    const TestRepository repository = withRemoteBranch();
    // The dialog decides, not the configuration.
    repository.git({u"config"_s, u"branch.autoSetupMerge"_s, tracks ? u"false"_s : u"always"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(lists(app, u"topic"_s));

    app.clickRef(u"origin (1)"_s);
    app.press(Qt::Key_Right);
    openFromPanel(app, u"topic"_s);
    QVERIFY(isChecked(app, u"createNew"_s));
    QVERIFY(!app.find<QAbstractButton>(u"useExisting"_s)->isEnabled());
    QCOMPARE(app.find<QLineEdit>(u"branchName"_s)->text(), u"topic"_s);
    QVERIFY(isChecked(app, u"trackRemote"_s));
    if (!tracks) {
        click(app, u"trackRemote"_s);
    }
    click(app, u"acceptButton"_s);

    const QString path = beside(repository, u"project-topic"_s);
    QTRY_VERIFY2(app.message().contains(path), qPrintable(app.message()));
    QCOMPARE(currentBranch(path), u"topic"_s);
    QCOMPARE(TestRepository::at(path).id(), repository.id(u"refs/remotes/origin/topic"_s));
    QCOMPARE(repository.git({u"for-each-ref"_s, u"--format=%(upstream)"_s, u"refs/heads/topic"_s}), tracks ? u"refs/remotes/origin/topic"_s : QString());
}

void TestCreateWorktree::remoteBranchWithALocalOneOffersThat()
{
    const TestRepository repository = withRemoteBranch();
    repository.git({u"branch"_s, u"--no-track"_s, u"topic"_s, u"HEAD~2"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(lists(app, u"topic"_s));
    // Close Branches so that only the remote's "topic" is left to find.
    app.clickRef(u"Branches (2)"_s);
    app.press(Qt::Key_Left);
    app.clickRef(u"origin (1)"_s);
    app.press(Qt::Key_Right);

    openFromPanel(app, u"topic"_s);

    QVERIFY(isChecked(app, u"useExisting"_s));
    QCOMPARE(app.find<QComboBox>(u"existingBranch"_s)->currentText(), u"topic"_s);
    QVERIFY(app.find<QLabel>(u"existingState"_s)->text().contains(u"different commit than “origin/topic”"_s));
    click(app, u"acceptButton"_s);

    const QString path = beside(repository, u"project-topic"_s);
    QTRY_VERIFY2(app.message().contains(path), qPrintable(app.message()));
    QCOMPARE(TestRepository::at(path).id(), repository.id(u"HEAD~2"_s));
}

void TestCreateWorktree::detachesHead()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openFromCommit(app, u"Commit 1"_s);

    // Nothing else is possible until a name is typed.
    QVERIFY(isChecked(app, u"createNew"_s));
    QVERIFY(!canCreate(app));
    click(app, u"detach"_s);
    const QString path = beside(repository, u"project-"_s + repository.git({u"rev-parse"_s, u"--short"_s, u"HEAD~2"_s}));
    QCOMPARE(folder(app), path);
    click(app, u"acceptButton"_s);

    QTRY_VERIFY2(app.message().contains(path), qPrintable(app.message()));
    QCOMPARE(currentBranch(path), QString());
    QCOMPARE(TestRepository::at(path).id(), repository.id(u"HEAD~2"_s));
    QCOMPARE(repository.git({u"branch"_s, u"--format=%(refname:short)"_s}), u"main"_s);
}

void TestCreateWorktree::worktreesSectionOffersIt_data()
{
    QTest::addColumn<QString>("row");
    QTest::addColumn<QString>("start");
    QTest::newRow("section") << u"Worktrees (2)"_s << u"main"_s;
    QTest::newRow("worktree") << u"linked: side"_s << u"side"_s;
}

void TestCreateWorktree::worktreesSectionOffersIt()
{
    QFETCH(const QString, row);
    QFETCH(const QString, start);
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    QTRY_VERIFY(lists(app, row));

    app.openRefMenu(row);
    QVERIFY(app.shows(u"worktreeMenu"_s));
    app.choose(u"worktreeMenu"_s, u"Create Worktree…"_s);
    QTRY_VERIFY(app.shows(u"createWorktreeDialog"_s));
    type(app, u"branchName"_s, u"another"_s);
    click(app, u"acceptButton"_s);

    const QString path = beside(repositories.main, u"project-another"_s);
    QTRY_VERIFY2(app.message().contains(path), qPrintable(app.message()));
    QCOMPARE(TestRepository::at(path).id(), repositories.main.id(start));
}

void TestCreateWorktree::explainsABranchInUse_data()
{
    QTest::addColumn<QString>("branch");
    QTest::newRow("here") << u"main"_s;
    QTest::newRow("in another worktree") << u"side"_s;
}

void TestCreateWorktree::explainsABranchInUse()
{
    QFETCH(const QString, branch);
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    QTRY_VERIFY(lists(app, u"linked: side"_s));

    openFromPanel(app, branch);
    QVERIFY(isChecked(app, u"createNew"_s));
    click(app, u"useExisting"_s);

    QVERIFY(!canCreate(app));
    const QString path = branch == u"main"_s ? repositories.main.path() : repositories.linked.path();
    QVERIFY2(problem(app).contains(path), qPrintable(problem(app)));
    click(app, u"detach"_s);
    QVERIFY(canCreate(app));
    QCOMPARE(problem(app), QString());
}

void TestCreateWorktree::explainsABranchName_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("explanation");
    QTest::newRow("invalid") << u"a..b"_s << u"can’t contain"_s;
    QTest::newRow("exists") << u"main"_s << u"already a branch"_s;
}

void TestCreateWorktree::explainsABranchName()
{
    QFETCH(const QString, name);
    QFETCH(const QString, explanation);
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openFromCommit(app, u"Commit 1"_s);

    type(app, u"branchName"_s, name);

    QVERIFY(!canCreate(app));
    QVERIFY2(problem(app).contains(explanation), qPrintable(problem(app)));
}

void TestCreateWorktree::explainsAFolder_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("explanation");
    QTest::addColumn<bool>("isUsable");
    QTest::newRow("not empty") << u"%1/full"_s << u"isn’t empty"_s << false;
    QTest::newRow("only a hidden file") << u"%1/hidden"_s << u"isn’t empty"_s << false;
    QTest::newRow("file") << u"%1/file"_s << u"already a file"_s << false;
    QTest::newRow("relative") << u"new"_s << u"full path"_s << false;
    QTest::newRow("nothing") << QString() << u"Enter a folder"_s << false;
    QTest::newRow("missing worktree") << u"%1/gone"_s << u"still has a worktree"_s << false;
    QTest::newRow("inside this worktree") << u"%1/project/inside"_s << u"untracked"_s << true;
    QTest::newRow("empty") << u"%1/empty"_s << QString() << true;
    QTest::newRow("in a new folder") << u"%1/new/deep/one"_s << QString() << true;
}

void TestCreateWorktree::explainsAFolder()
{
    QFETCH(const QString, name);
    QFETCH(const QString, explanation);
    QFETCH(const bool, isUsable);
    const TestRepository repository = Fixtures::linear();
    repository.write(u"../full/file"_s, "content\n");
    repository.write(u"../hidden/.file"_s, "content\n");
    repository.write(u"../file"_s, "content\n");
    QVERIFY(QDir().mkpath(beside(repository, u"empty"_s)));
    repository.git({u"worktree"_s, u"add"_s, u"--quiet"_s, u"--detach"_s, beside(repository, u"gone"_s)});
    QVERIFY(QDir(beside(repository, u"gone"_s)).removeRecursively());
    AppDriver app({repository.path()});
    openFromCommit(app, u"Commit 1"_s);
    click(app, u"detach"_s);

    const QString path = name.contains(u"%1"_s) ? name.arg(QFileInfo(repository.path()).path()) : name;
    type(app, u"worktreeFolder"_s, path);

    QCOMPARE(canCreate(app), isUsable);
    QVERIFY2(explanation.isEmpty() ? problem(app).isEmpty() : problem(app).contains(explanation), qPrintable(problem(app)));
    if (isUsable) {
        click(app, u"acceptButton"_s);
        QTRY_VERIFY2(app.message().contains(path), qPrintable(app.message()));
        QCOMPARE(TestRepository::at(path).id(), repository.id(u"HEAD~2"_s));
    }
}

void TestCreateWorktree::suggestsAFreeFolderBesideTheMainWorktree()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    repositories.main.git({u"branch"_s, u"topic"_s});
    repositories.main.write(u"../project-topic/file"_s, "content\n");
    AppDriver app({repositories.linked.path()});
    QTRY_VERIFY(lists(app, u"linked: side"_s));

    openFromPanel(app, u"topic"_s);

    QCOMPARE(folder(app), beside(repositories.main, u"project-topic-2"_s));
    QVERIFY(canCreate(app));
    // A folder that was typed stays when the branch changes.
    type(app, u"worktreeFolder"_s, beside(repositories.main, u"mine"_s));
    click(app, u"detach"_s);
    QCOMPARE(folder(app), beside(repositories.main, u"mine"_s));
}

void TestCreateWorktree::suggestsAFolderForABareRepository()
{
    const TestRepository source = Fixtures::linear();
    source.git({u"branch"_s, u"topic"_s});
    const QString parent = newTemporaryDirectory();
    source.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, parent + u"/server.git"_s});
    AppDriver app({parent + u"/server.git"_s});
    QTRY_VERIFY(lists(app, u"main"_s));

    // HEAD names it, but no files are checked out.
    openFromPanel(app, u"main"_s);

    QVERIFY(isChecked(app, u"useExisting"_s));
    const QString path = parent + u"/server-main"_s;
    QCOMPARE(folder(app), path);
    click(app, u"acceptButton"_s);
    QTRY_VERIFY2(app.message().contains(path), qPrintable(app.message()));
    QCOMPARE(currentBranch(path), u"main"_s);
}

void TestCreateWorktree::picksTheFolderToPutItIn()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic"_s});
    repository.write(u"../trees/other/file"_s, "content\n");
    AppDriver app({repository.path()});
    QTRY_VERIFY(lists(app, u"topic"_s));
    openFromPanel(app, u"topic"_s);

    click(app, u"browseFolder"_s);
    auto *dialog = app.find<QFileDialog>(u"worktreeFolderDialog"_s);
    QVERIFY(dialog);
    auto *edit = dialog->findChild<QLineEdit *>(u"fileNameEdit"_s);
    QVERIFY(edit);
    edit->setText(beside(repository, u"trees"_s));
    QTest::keyClick(edit, Qt::Key_Return);

    QTRY_COMPARE(folder(app), beside(repository, u"trees/project-topic"_s));
    QVERIFY(canCreate(app));
}

void TestCreateWorktree::cancellingCreatesNothing()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(lists(app, u"topic"_s));
    openFromPanel(app, u"topic"_s);

    app.press(Qt::Key_Escape);

    QTRY_VERIFY(!app.shows(u"createWorktreeDialog"_s));
    QCOMPARE(worktreeCount(repository), 1);
    QVERIFY(!QFile::exists(beside(repository, u"project-topic"_s)));
}

void TestCreateWorktree::noCommitsMeansNoWorktree()
{
    const TestRepository repository = Fixtures::empty();
    AppDriver app({repository.path()});
    QTRY_VERIFY(app.title().startsWith(u"project"_s));
    QVERIFY(!app.menuItem(u"Commands"_s, u"Create Worktree…"_s)->isEnabled());
}

void TestCreateWorktree::failureSaysThatTheBranchWasCreated()
{
    const TestRepository repository = Fixtures::linear();
    breakCheckouts(repository);
    AppDriver app({repository.path()});
    openFromCommit(app, u"Commit 1"_s);
    type(app, u"branchName"_s, u"fresh"_s);
    click(app, u"acceptButton"_s);

    QTRY_VERIFY2(failure(app).contains(u"smudge filter"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"the new branch “fresh” was created"_s), qPrintable(failure(app)));
    QCOMPARE(worktreeCount(repository), 1);
    QCOMPARE(repository.id(u"fresh"_s), repository.id(u"HEAD~2"_s));
    QTRY_VERIFY(lists(app, u"fresh"_s));
}

void TestCreateWorktree::failingHookSaysThatTheWorktreeWasCreated()
{
    const TestRepository repository = Fixtures::linear();
    repository.setHook(u"post-checkout"_s, "echo hook complaint\nexit 1\n");
    AppDriver app({repository.path()});
    openFromCommit(app, u"Commit 1"_s);
    type(app, u"branchName"_s, u"fresh"_s);
    click(app, u"acceptButton"_s);

    QTRY_VERIFY2(failure(app).contains(u"hook complaint"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"The worktree was created nevertheless"_s), qPrintable(failure(app)));
    QCOMPARE(currentBranch(beside(repository, u"project-fresh"_s)), u"fresh"_s);
    QTRY_VERIFY(lists(app, u"project-fresh: fresh"_s));
}

void TestCreateWorktree::failureForAnExistingBranchLeavesNothing()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(lists(app, u"topic"_s));
    openFromPanel(app, u"topic"_s);
    // Git would now check out the tag's commit without a branch.
    repository.git({u"tag"_s, u"topic"_s});
    repository.git({u"branch"_s, u"--quiet"_s, u"-D"_s, u"topic"_s});
    click(app, u"acceptButton"_s);

    QTRY_VERIFY2(failure(app).contains(u"refs/heads/topic"_s), qPrintable(failure(app)));
    QVERIFY(!failure(app).contains(u"nevertheless"_s));
    QCOMPARE(worktreeCount(repository), 1);
}

APP_TEST_MAIN(TestCreateWorktree)
#include "test_createworktree.moc"
