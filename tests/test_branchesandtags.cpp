#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>

using namespace Qt::StringLiterals;

class TestBranchesAndTags : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void createsBranchAtSelectedCommit();
    void createsBranchAndChecksItOut();
    void bareRepositoryOffersNoCheckout();
    void explainsBadNames_data();
    void explainsBadNames();
    void renamesFromGrid();
    void renamesFromLeftPanel();
    void renamesIntoOwnFolder();
    void createsLightweightTag();
    void createsAnnotatedTag();
    void deletesBranchWithNothingToLose();
    void deletingUnmergedBranchStatesLoss();
    void cancelIsDefault_data();
    void cancelIsDefault();
    void currentBranchCannotBeDeleted();
    void branchOfOtherWorktreeCannotBeDeleted();
    void choosesBetweenSeveralRefs();
    void deletesTags();
    void deletingLastRefToCommitsStatesLoss();
    void branchThatMovedIsNotDeleted();
    void commitMenuOffersWhatApplies();
    void refMenuOffersWhatApplies_data();
    void refMenuOffersWhatApplies();
    void refMenuActsOnItsRef();
    void hiddenRefIsNotActedOn();
    void onlyOneChangeAtATime();
    void failureShowsCommandAndFullOutput();
    void refreshesAfterFailure();
    void lockFileIsReportedAndKept_data();
    void lockFileIsReportedAndKept();
    void closingWaitsForRunningCommand();
    void closingStopsIfCommandFails();
    void switchingRepositoryLetsCommandFinish();
};

namespace
{
QStringList refs(const TestRepository &repository, const QString &prefix)
{
    return repository.git({u"for-each-ref"_s, u"--format=%(refname:lstrip=2)"_s, prefix}).split(u'\n', Qt::SkipEmptyParts);
}

QStringList branches(const TestRepository &repository)
{
    return refs(repository, u"refs/heads"_s);
}

QStringList tags(const TestRepository &repository)
{
    return refs(repository, u"refs/tags"_s);
}

/// Every ref, what it points at, and HEAD.
QString state(const TestRepository &repository)
{
    return repository.git({u"for-each-ref"_s}) + u"\n"_s + repository.git({u"status"_s, u"--porcelain=v2"_s, u"--branch"_s});
}

void typeName(const AppDriver &app, const QString &name)
{
    auto *field = app.find<QLineEdit>(u"refName"_s);
    QVERIFY2(field, "No dialog asks for a name");
    QTRY_VERIFY(field->hasFocus());
    field->selectAll();
    QTest::keyClicks(field, name);
}

QString problem(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"refProblem"_s);
    return label ? label->text() : u"no dialog"_s;
}

QPushButton *acceptButton(const AppDriver &app)
{
    return app.find<QPushButton>(u"acceptButton"_s);
}

QString confirmation(const AppDriver &app)
{
    const auto *box = app.find<QMessageBox>(u"confirmation"_s);
    return box ? box->text() + u'\n' + box->informativeText() : QString();
}

void confirm(const AppDriver &app)
{
    auto *button = app.find<QPushButton>(u"confirmButton"_s);
    QVERIFY(button);
    button->click();
}

/// What the failure dialog says: the explanation, then the command and its output.
QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

bool isEnabled(const AppDriver &app, const QString &command)
{
    const QAction *action = app.menuItem(u"Commands"_s, command);
    return action && action->isEnabled();
}

/// Waits until the commits and their refs are loaded.
void waitForRefs(const AppDriver &app, const TestRepository &repository)
{
    const QString heading = u"Branches (%1)"_s.arg(branches(repository).size());
    const auto shown = [&app, heading] {
        const auto *tree = app.find<QAbstractItemView>(u"refsTree"_s);
        return tree && tree->model()->index(0, 0).data().toString() == heading;
    };
    QTRY_VERIFY(shown());
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
}
}

void TestBranchesAndTags::createsBranchAtSelectedCommit()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 2"_s);

    app.press(Qt::CTRL | Qt::Key_B);
    typeName(app, u"feature/new"_s);
    app.find<QCheckBox>(u"checkOut"_s)->setChecked(false);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(branches(repository), QStringList({u"feature/new"_s, u"main"_s}));
    QCOMPARE(repository.id(u"feature/new"_s), repository.id(u"main~1"_s));
    QCOMPARE(repository.git({u"branch"_s, u"--show-current"_s}), u"main"_s);
    waitForRefs(app, repository);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Commit 2"_s});
}

void TestBranchesAndTags::createsBranchAndChecksItOut()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 2"_s);

    app.press(Qt::CTRL | Qt::Key_B);
    typeName(app, u"other"_s);
    app.find<QCheckBox>(u"checkOut"_s)->setChecked(true);
    app.press(Qt::Key_Return);

    QTRY_VERIFY2(app.title().contains(u"(other)"_s), qPrintable(app.title()));
    QCOMPARE(repository.git({u"branch"_s, u"--show-current"_s}), u"other"_s);
    QCOMPARE(repository.id(), repository.id(u"main~1"_s));
}

void TestBranchesAndTags::bareRepositoryOffersNoCheckout()
{
    const TestRepository source = Fixtures::linear();
    const QString path = newTemporaryDirectory() + u"/bare.git"_s;
    source.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, source.path(), path});
    AppDriver app({path});
    const TestRepository repository = TestRepository::at(path);
    waitForRefs(app, repository);

    app.press(Qt::CTRL | Qt::Key_B);
    QVERIFY(!app.shows(u"checkOut"_s));
    typeName(app, u"other"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(branches(repository), QStringList({u"main"_s, u"other"_s}));
}

void TestBranchesAndTags::explainsBadNames_data()
{
    QTest::addColumn<int>("key");
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("explanation");
    const int branch = Qt::Key_B;
    const int tag = Qt::Key_T;

    QTest::newRow("space") << branch << u"my branch"_s << u"spaces"_s;
    QTest::newRow("symbol") << branch << u"what?"_s << u"“?”"_s;
    QTest::newRow("backslash") << branch << u"a\\b"_s << u"“\\”"_s;
    QTest::newRow("two dots") << branch << u"a..b"_s << u"“..”"_s;
    QTest::newRow("at brace") << branch << u"a@{b"_s << u"“@{”"_s;
    QTest::newRow("only at") << branch << u"@"_s << u"“@”"_s;
    QTest::newRow("leading dash") << branch << u"-x"_s << u"“-”"_s;
    QTest::newRow("leading dot") << branch << u"a/.b"_s << u"start with a dot"_s;
    QTest::newRow("trailing dot") << branch << u"a."_s << u"end with a dot"_s;
    QTest::newRow("lock") << branch << u"a.lock/b"_s << u"“.lock”"_s;
    QTest::newRow("leading slash") << branch << u"/a"_s << u"slash"_s;
    QTest::newRow("trailing slash") << branch << u"a/"_s << u"slash"_s;
    QTest::newRow("double slash") << branch << u"a//b"_s << u"slash"_s;
    QTest::newRow("reserved") << branch << u"HEAD"_s << u"“HEAD”"_s;
    QTest::newRow("existing branch") << branch << u"main"_s << u"already a branch called “main”"_s;
    QTest::newRow("branch is a folder") << branch << u"group"_s << u"“group/item”"_s;
    QTest::newRow("branch below a branch") << branch << u"main/x"_s << u"“main”"_s;
    QTest::newRow("tag: space") << tag << u"v 1"_s << u"spaces"_s;
    QTest::newRow("existing tag") << tag << u"v1"_s << u"already a tag called “v1”"_s;
    // Each kind has its own names.
    QTest::newRow("tag named like a branch") << tag << u"main"_s << QString();
    QTest::newRow("branch named like a tag") << branch << u"v1"_s << QString();
    QTest::newRow("good") << branch << u"fix/ünï-1.2_x@y"_s << QString();
}

void TestBranchesAndTags::explainsBadNames()
{
    QFETCH(const int, key);
    QFETCH(const QString, name);
    QFETCH(const QString, explanation);
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"group/item"_s});
    repository.git({u"tag"_s, u"v1"_s});
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitForRefs(app, repository);

    app.press(Qt::CTRL | Qt::Key(key));
    QVERIFY(acceptButton(app));
    QVERIFY(!acceptButton(app)->isEnabled());
    app.find<QLineEdit>(u"refName"_s)->setText(name);

    QCOMPARE(acceptButton(app)->isEnabled(), explanation.isEmpty());
    if (explanation.isEmpty()) {
        QCOMPARE(problem(app), QString());
        return;
    }
    QVERIFY2(problem(app).contains(explanation), qPrintable(problem(app)));
    app.press(Qt::Key_Return);
    QVERIFY(app.shows(u"refName"_s));
    QCOMPARE(state(repository), before);
}

void TestBranchesAndTags::renamesFromGrid()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 3"_s);

    app.press(Qt::Key_F2);
    QCOMPARE(app.find<QLineEdit>(u"refName"_s)->text(), u"main"_s);
    QVERIFY(!acceptButton(app)->isEnabled());
    typeName(app, u"trunk"_s);
    app.press(Qt::Key_Return);

    QTRY_VERIFY2(app.title().contains(u"(trunk)"_s), qPrintable(app.title()));
    QCOMPARE(branches(repository), QStringList{u"trunk"_s});
}

void TestBranchesAndTags::renamesFromLeftPanel()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"side"_s});
    // A tag with the same name must not confuse anything.
    repository.git({u"tag"_s, u"side"_s, u"HEAD~1"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickRef(u"side"_s);

    app.press(Qt::Key_F2);
    typeName(app, u"next"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(branches(repository), QStringList({u"main"_s, u"next"_s}));
    QCOMPARE(repository.id(u"refs/heads/next"_s), repository.id(u"main"_s));
    QCOMPARE(tags(repository), QStringList{u"side"_s});
}

void TestBranchesAndTags::renamesIntoOwnFolder()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);

    app.press(Qt::Key_F2);
    typeName(app, u"main/old"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(branches(repository), QStringList{u"main/old"_s});
}

void TestBranchesAndTags::createsLightweightTag()
{
    const TestRepository repository = Fixtures::linear();
    // This setting must not turn it into a signed tag, which would need a message.
    repository.git({u"config"_s, u"tag.gpgSign"_s, u"true"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 1"_s);

    app.press(Qt::CTRL | Qt::Key_T);
    typeName(app, u"v1.0"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(tags(repository), QStringList{u"v1.0"_s});
    QCOMPARE(repository.id(u"v1.0"_s), repository.id(u"main~2"_s));
}

void TestBranchesAndTags::createsAnnotatedTag()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 2"_s);

    app.press(Qt::CTRL | Qt::Key_T);
    typeName(app, u"v2.0"_s);
    QVERIFY(!app.find<QPlainTextEdit>(u"tagMessage"_s)->isEnabled());
    app.find<QCheckBox>(u"annotated"_s)->click();
    QVERIFY(!acceptButton(app)->isEnabled());
    QVERIFY2(problem(app).contains(u"message"_s), qPrintable(problem(app)));
    // Lines starting with # are part of the message, not comments.
    app.find<QPlainTextEdit>(u"tagMessage"_s)->setPlainText(u"Second release\n\n#12 is fixed"_s);
    acceptButton(app)->click();

    QTRY_COMPARE(tags(repository), QStringList{u"v2.0"_s});
    QCOMPARE(repository.git({u"cat-file"_s, u"-t"_s, u"v2.0"_s}), u"tag"_s);
    QCOMPARE(repository.id(u"v2.0^{commit}"_s), repository.id(u"main~1"_s));
    QCOMPARE(repository.git({u"for-each-ref"_s, u"--format=%(contents)"_s, u"refs/tags/v2.0"_s}).trimmed(), u"Second release\n\n#12 is fixed"_s);
}

void TestBranchesAndTags::deletesBranchWithNothingToLose()
{
    const TestRepository repository = Fixtures::merged();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Feature work"_s);

    app.press(Qt::Key_Delete);
    QTRY_VERIFY2(confirmation(app).contains(u"“feature”"_s), qPrintable(confirmation(app)));
    QVERIFY2(confirmation(app).contains(u"No commits will be lost"_s), qPrintable(confirmation(app)));
    confirm(app);

    QTRY_COMPARE(branches(repository), QStringList{u"main"_s});
    waitForRefs(app, repository);
}

void TestBranchesAndTags::deletingUnmergedBranchStatesLoss()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"Kept by a tag"_s);
    repository.git({u"tag"_s, u"keep"_s});
    repository.commit(u"Lost <b>one</b>"_s);
    repository.commit(u"Lost two"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickRef(u"topic"_s);

    app.press(Qt::Key_Delete);
    QTRY_VERIFY(!confirmation(app).isEmpty());
    const QString text = confirmation(app);
    QVERIFY2(text.contains(u"2 commits"_s), qPrintable(text));
    QVERIFY2(text.contains(u"Lost <b>one</b>"_s), qPrintable(text));
    QVERIFY2(text.contains(u"Lost two"_s), qPrintable(text));
    QVERIFY2(!text.contains(u"Kept by a tag"_s), qPrintable(text));
    confirm(app);

    QTRY_COMPARE(branches(repository), QStringList{u"main"_s});
}

void TestBranchesAndTags::cancelIsDefault_data()
{
    QTest::addColumn<QString>("ref");
    QTest::addColumn<int>("key");
    QTest::newRow("branch, Enter") << u"topic"_s << int(Qt::Key_Return);
    QTest::newRow("branch, Escape") << u"topic"_s << int(Qt::Key_Escape);
    QTest::newRow("tag, Enter") << u"v1"_s << int(Qt::Key_Return);
    QTest::newRow("tag, Escape") << u"v1"_s << int(Qt::Key_Escape);
}

void TestBranchesAndTags::cancelIsDefault()
{
    QFETCH(const QString, ref);
    QFETCH(const int, key);
    TestRepository repository = Fixtures::linear();
    repository.git({u"tag"_s, u"v1"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickRef(u"Tags (1)"_s);
    app.press(Qt::Key_Right);
    app.clickRef(ref);

    app.press(Qt::Key_Delete);
    QTRY_VERIFY(!confirmation(app).isEmpty());
    app.press(Qt::Key(key));

    QTRY_VERIFY(confirmation(app).isEmpty());
    // Had deleting started, this would stay disabled until it finished.
    QTRY_VERIFY(isEnabled(app, u"Create Branch…"_s));
    QCOMPARE(state(repository), before);
}

void TestBranchesAndTags::currentBranchCannotBeDeleted()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);

    app.openCommitMenu(u"Commit 3"_s);
    QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(u"Delete Branch or Tag"_s));
    app.press(Qt::Key_Escape);
    app.openRefMenu(u"main"_s);
    QVERIFY(app.disabledEntries(u"refMenu"_s).contains(u"Delete…"_s));
}

void TestBranchesAndTags::branchOfOtherWorktreeCannotBeDeleted()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    waitForRefs(app, repositories.main);

    app.openRefMenu(u"side"_s);
    QVERIFY(app.disabledEntries(u"refMenu"_s).contains(u"Delete…"_s));
    QVERIFY(app.enabledEntries(u"refMenu"_s).contains(u"Rename…"_s));
}

void TestBranchesAndTags::choosesBetweenSeveralRefs()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"one"_s});
    repository.git({u"branch"_s, u"two&half"_s});
    repository.git({u"tag"_s, u"v1"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 3"_s);

    app.press(Qt::Key_F2);
    QCOMPARE(app.enabledEntries(u"renameMenu"_s), QStringList({u"main"_s, u"one"_s, u"two&half"_s}));
    app.press(Qt::Key_Escape);

    app.press(Qt::Key_Delete);
    QCOMPARE(app.enabledEntries(u"deleteMenu"_s), QStringList({u"one"_s, u"two&half"_s, u"v1"_s}));
    QCOMPARE(app.disabledEntries(u"deleteMenu"_s), QStringList{u"main"_s});
    app.choose(u"deleteMenu"_s, u"two&half"_s);
    QTRY_VERIFY(confirmation(app).contains(u"“two&half”"_s));
    confirm(app);

    QTRY_COMPARE(branches(repository), QStringList({u"main"_s, u"one"_s}));
    QCOMPARE(tags(repository), QStringList{u"v1"_s});
}

void TestBranchesAndTags::deletesTags()
{
    const TestRepository repository = Fixtures::linear();
    // A branch with the same name must survive.
    repository.git({u"branch"_s, u"v1"_s});
    repository.git({u"tag"_s, u"-a"_s, u"-m"_s, u"First"_s, u"v1"_s, u"HEAD~1"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 2"_s);

    app.press(Qt::Key_Delete);
    QTRY_VERIFY2(confirmation(app).contains(u"tag “v1”"_s), qPrintable(confirmation(app)));
    QVERIFY2(confirmation(app).contains(u"message"_s), qPrintable(confirmation(app)));
    confirm(app);

    QTRY_COMPARE(tags(repository), QStringList());
    QCOMPARE(branches(repository), QStringList({u"main"_s, u"v1"_s}));
}

void TestBranchesAndTags::deletingLastRefToCommitsStatesLoss()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
    repository.commit(u"Only tagged"_s);
    repository.git({u"tag"_s, u"v1"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Only tagged"_s);

    app.press(Qt::Key_Delete);

    QTRY_VERIFY2(confirmation(app).contains(u"1 commit "_s), qPrintable(confirmation(app)));
    QVERIFY(confirmation(app).contains(u"Only tagged"_s));
}

void TestBranchesAndTags::branchThatMovedIsNotDeleted()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic"_s, u"HEAD~2"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickRef(u"topic"_s);
    app.press(Qt::Key_Delete);
    QTRY_VERIFY(!confirmation(app).isEmpty());

    // Someone else moves it while the confirmation is open.
    repository.git({u"branch"_s, u"--force"_s, u"topic"_s, u"HEAD~1"_s});
    confirm(app);

    QTRY_VERIFY2(failure(app).contains(u"changed"_s), qPrintable(failure(app)));
    QCOMPARE(repository.id(u"topic"_s), repository.id(u"main~1"_s));
}

void TestBranchesAndTags::commitMenuOffersWhatApplies()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic"_s, u"HEAD~1"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);

    app.openCommitMenu(u"Commit 2"_s);
    QStringList enabled = app.enabledEntries(u"commitMenu"_s);
    for (const QString &entry : {u"Create Branch…"_s, u"Create Tag…"_s, u"Rename Branch"_s, u"Delete Branch or Tag"_s}) {
        QVERIFY2(enabled.contains(entry), qPrintable(entry));
    }
    app.choose(u"commitMenu"_s, u"Rename Branch"_s);
    QTRY_COMPARE(app.enabledEntries(u"renameMenu"_s), QStringList{u"topic"_s});
    app.press(Qt::Key_Escape);
    app.press(Qt::Key_Escape);

    app.openCommitMenu(u"Commit 1"_s);
    enabled = app.enabledEntries(u"commitMenu"_s);
    QVERIFY(enabled.contains(u"Create Branch…"_s));
    QVERIFY(enabled.contains(u"Create Tag…"_s));
    const QStringList disabled = app.disabledEntries(u"commitMenu"_s);
    QVERIFY(disabled.contains(u"Rename Branch"_s));
    QVERIFY(disabled.contains(u"Delete Branch or Tag"_s));
}

void TestBranchesAndTags::refMenuOffersWhatApplies_data()
{
    QTest::addColumn<QString>("section");
    QTest::addColumn<QString>("ref");
    QTest::addColumn<QStringList>("enabled");
    const QString merge = u"Merge into Current Branch…"_s;
    const QString checkOut = u"Check Out"_s;
    const QString createBranch = u"Create Branch Here…"_s;
    const QString createTag = u"Create Tag Here…"_s;
    const QString createWorktree = u"Create Worktree…"_s;
    const QString rename = u"Rename…"_s;
    const QString remove = u"Delete…"_s;
    QTest::newRow("branch") << QString() << u"topic"_s << QStringList{checkOut, createBranch, createTag, createWorktree, rename, remove};
    QTest::newRow("current branch") << QString() << u"main (1↑)"_s << QStringList{createBranch, createTag, createWorktree, rename};
    QTest::newRow("remote branch") << u"origin (1)"_s << u"main"_s << QStringList{checkOut, merge, createBranch, createTag, createWorktree, remove};
    QTest::newRow("tag") << u"Tags (2)"_s << u"v1"_s << QStringList{checkOut, createBranch, createTag, createWorktree, remove};
    QTest::newRow("tag of a file") << u"Tags (2)"_s << u"file"_s << QStringList{remove};
    QTest::newRow("stash") << u"Stashes (1)"_s << u"stash@{0}: On main: Work"_s << QStringList{u"Apply Stash"_s, u"Pop Stash"_s, u"Drop Stash…"_s};
}

void TestBranchesAndTags::refMenuOffersWhatApplies()
{
    QFETCH(const QString, section);
    QFETCH(const QString, ref);
    QFETCH(const QStringList, enabled);
    TestRepository repository = Fixtures::linear();
    const QString remote = newTemporaryDirectory();
    repository.git({u"init"_s, u"--quiet"_s, u"--bare"_s, remote});
    repository.git({u"remote"_s, u"add"_s, u"origin"_s, remote});
    repository.git({u"push"_s, u"--quiet"_s, u"--set-upstream"_s, u"origin"_s, u"main"_s});
    repository.commit(u"Ahead"_s);
    repository.git({u"branch"_s, u"topic"_s});
    repository.git({u"tag"_s, u"v1"_s});
    repository.git({u"tag"_s, u"file"_s, u"HEAD:Ahead.txt"_s});
    repository.write(u"Ahead.txt"_s, "changed\n");
    repository.git({u"stash"_s, u"push"_s, u"--quiet"_s, u"-m"_s, u"Work"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    if (!section.isEmpty()) {
        if (ref == u"main"_s) {
            // Close Branches so that only the remote's "main" is left to find.
            app.clickRef(u"Branches (2)"_s);
            app.press(Qt::Key_Left);
        }
        app.clickRef(section);
        app.press(Qt::Key_Right);
    }

    app.openRefMenu(ref);

    QVERIFY(app.shows(u"refMenu"_s));
    QCOMPARE(app.enabledEntries(u"refMenu"_s), enabled);
    QCOMPARE(app.enabledEntries(u"refMenu"_s).size() + app.disabledEntries(u"refMenu"_s).size(), 10);
}

void TestBranchesAndTags::refMenuActsOnItsRef()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic"_s, u"HEAD~2"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);

    app.openRefMenu(u"topic"_s);
    app.choose(u"refMenu"_s, u"Create Tag Here…"_s);
    typeName(app, u"v1"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(tags(repository), QStringList{u"v1"_s});
    QCOMPARE(repository.id(u"v1"_s), repository.id(u"main~2"_s));
}

void TestBranchesAndTags::hiddenRefIsNotActedOn()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"topic"_s});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickRef(u"topic"_s);

    app.press(Qt::Key_F3);
    QTest::keyClicks(QApplication::focusWidget(), u"main"_s);
    app.press(Qt::Key_F2);

    QVERIFY(!app.shows(u"refName"_s));
}

void TestBranchesAndTags::onlyOneChangeAtATime()
{
    TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    QVERIFY(isEnabled(app, u"Create Branch…"_s));
    repository.hold();

    app.press(Qt::CTRL | Qt::Key_T);
    typeName(app, u"v1"_s);
    app.press(Qt::Key_Return);
    QTRY_VERIFY(repository.isHolding());

    QVERIFY(!isEnabled(app, u"Create Branch…"_s));
    QVERIFY(!isEnabled(app, u"Create Tag…"_s));
    app.clickCommit(u"Commit 3"_s);
    app.press(Qt::CTRL | Qt::Key_B);
    app.press(Qt::Key_F2);
    QVERIFY(!app.shows(u"refName"_s));
    // Reading goes on as usual, and doesn't bring the commands back early.
    app.press(Qt::Key_F5);
    app.clickCommit(u"Commit 1"_s);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Commit 1"_s});
    QVERIFY(!isEnabled(app, u"Create Branch…"_s));

    repository.release();
    QTRY_VERIFY(isEnabled(app, u"Create Branch…"_s));
    QCOMPARE(tags(repository), QStringList{u"v1"_s});
}

void TestBranchesAndTags::failureShowsCommandAndFullOutput()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    repository.setHook(u"reference-transaction"_s, "echo first to stdout\necho then to stderr >&2\nseq 200\nexit 1\n");

    app.press(Qt::CTRL | Qt::Key_B);
    typeName(app, u"topic"_s);
    app.find<QCheckBox>(u"checkOut"_s)->setChecked(false);
    app.press(Qt::Key_Return);

    QTRY_VERIFY(!failure(app).isEmpty());
    const QString text = failure(app);
    QVERIFY2(text.contains(u"“topic” could not be created"_s), qPrintable(text));
    QVERIFY2(text.contains(u"git branch "_s) && text.contains(repository.id()), qPrintable(text));
    QVERIFY2(text.contains(u"first to stdout\nthen to stderr\n1\n2\n"_s) && text.contains(u"\n200\n"_s), qPrintable(text));
    QVERIFY2(text.contains(u"fatal: "_s), qPrintable(text));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(failure(app).isEmpty());
    QVERIFY(isEnabled(app, u"Create Branch…"_s));
}

void TestBranchesAndTags::refreshesAfterFailure()
{
    TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 1"_s);
    repository.commit(u"Made elsewhere"_s);
    // Checking out Commit 1 would overwrite this.
    repository.git({u"rm"_s, u"--quiet"_s, u"--cached"_s, u"Commit 2.txt"_s});

    app.press(Qt::CTRL | Qt::Key_B);
    typeName(app, u"topic"_s);
    app.find<QCheckBox>(u"checkOut"_s)->setChecked(true);
    app.press(Qt::Key_Return);
    QTRY_VERIFY(app.shows(u"localChangesDialog"_s));
    app.press(Qt::Key_Return); // Keep the changes.

    QTRY_VERIFY(!failure(app).isEmpty());
    QCOMPARE(branches(repository), QStringList{u"main"_s});
    QTRY_COMPARE(app.subjects().value(0), u"Made elsewhere"_s);
}

void TestBranchesAndTags::lockFileIsReportedAndKept_data()
{
    QTest::addColumn<QString>("lock");
    QTest::newRow("index") << u".git/index.lock"_s;
    QTest::newRow("branch") << u".git/refs/heads/topic.lock"_s;
    QTest::newRow("HEAD") << u".git/HEAD.lock"_s;
}

void TestBranchesAndTags::lockFileIsReportedAndKept()
{
    QFETCH(const QString, lock);
    const TestRepository repository = Fixtures::linear();
    repository.write(lock, {});
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    app.clickCommit(u"Commit 1"_s);

    app.press(Qt::CTRL | Qt::Key_B);
    typeName(app, u"topic"_s);
    app.find<QCheckBox>(u"checkOut"_s)->setChecked(true);
    app.press(Qt::Key_Return);

    QTRY_VERIFY(!failure(app).isEmpty());
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    QVERIFY2(message->text().contains(repository.path(lock)), qPrintable(failure(app)));
    QVERIFY(QFile::exists(repository.path(lock)));
}

void TestBranchesAndTags::closingWaitsForRunningCommand()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    repository.hold();
    app.press(Qt::CTRL | Qt::Key_T);
    typeName(app, u"v1"_s);
    app.press(Qt::Key_Return);
    QTRY_VERIFY(repository.isHolding());

    app.press(Qt::CTRL | Qt::Key_Q);
    QVERIFY(app.shows(u"mainWindow"_s));
    QVERIFY2(app.message().contains(u"will close"_s), qPrintable(app.message()));

    repository.release();
    QTRY_VERIFY(!app.shows(u"mainWindow"_s));
    QCOMPARE(tags(repository), QStringList{u"v1"_s});
}

void TestBranchesAndTags::closingStopsIfCommandFails()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    repository.setHook(u"reference-transaction"_s,
                       "touch .git/holding\nfor i in $(seq 600); do [ -e .git/released ] && break; sleep 0.05; done\necho refused\nexit 1\n");
    app.press(Qt::CTRL | Qt::Key_T);
    typeName(app, u"v1"_s);
    app.press(Qt::Key_Return);
    QTRY_VERIFY(repository.isHolding());
    app.window()->close();

    repository.release();

    QTRY_VERIFY2(failure(app).contains(u"refused"_s), qPrintable(failure(app)));
    QVERIFY(app.shows(u"mainWindow"_s));
}

void TestBranchesAndTags::switchingRepositoryLetsCommandFinish()
{
    const TestRepository repository = Fixtures::linear();
    const TestRepository other = Fixtures::linear(2);
    AppDriver app({repository.path()});
    waitForRefs(app, repository);
    repository.hold();
    app.press(Qt::CTRL | Qt::Key_T);
    typeName(app, u"v1"_s);
    app.press(Qt::Key_Return);
    QTRY_VERIFY(repository.isHolding());

    app.openWithPicker(other.path());
    QTRY_COMPARE(app.subjects().size(), 2);
    repository.release();

    QTRY_COMPARE(tags(repository), QStringList{u"v1"_s});
    QTRY_VERIFY(isEnabled(app, u"Create Branch…"_s));
    QCOMPARE(tags(other), QStringList());
}

APP_TEST_MAIN(TestBranchesAndTags)
#include "test_branchesandtags.moc"
