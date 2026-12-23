#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QListWidget>
#include <QRadioButton>
#include <QScreen>
#include <QScrollBar>

using namespace Qt::StringLiterals;

class TestCheckout : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void doubleClickChecksOutBranch();
    void keepsChanges();
    void stashesChanges();
    void discardsChangesAfterConfirmation();
    void confirmationNamesEveryFile();
    void cancellingLosesNothing_data();
    void cancellingLosesNothing();
    void keptChangesAreNeverOverwritten();
    void untrackedAndIgnoredFilesAreNeverOverwritten_data();
    void untrackedAndIgnoredFilesAreNeverOverwritten();
    void changesMadeSinceConfirmationAreNotDiscarded();
    void confirmedFilesEditedAgainAreNotDiscarded();
    void untrackedFilesNeedNoChoice();
    void unfinishedMergeIsNotStashedAway();
    void failingHookLeavesStashInPlace();
    void commitMenuListsBranchesAtCommit();
    void explainsDetachedCheckout();
    void warnsBeforeLeavingCommitsBehind();
    void dialogFindsBranch();
    void dialogOffersNoCurrentBranch();
    void remoteBranchBecomesTrackingBranch();
    void remoteBranchWithExistingLocalBranch_data();
    void remoteBranchWithExistingLocalBranch();
    void explainsBranchOfOtherWorktree();
    void newBranchAsksAboutChanges();
    void newBranchAtHeadKeepsChanges();
    void bareRepositoryHasNothingToCheckOut();
};

namespace
{
/// "First" on main and "Topic work" on topic, which changes shared.txt, adds added.txt and leaves other.txt alone.
TestRepository withTopic()
{
    TestRepository repository;
    repository.write(u".gitignore"_s, "*.ignored\n");
    repository.write(u"shared.txt"_s, "base\n");
    repository.write(u"other.txt"_s, "base\n");
    repository.commit(u"First"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.write(u"shared.txt"_s, "topic\n");
    repository.write(u"added.txt"_s, "topic\n");
    repository.write(u"built.ignored"_s, "topic\n");
    repository.git({u"add"_s, u"--force"_s, u"built.ignored"_s});
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    return repository;
}

QByteArray content(const TestRepository &repository, const QString &file)
{
    QFile opened(repository.path(file));
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : "missing"_ba;
}

QString currentBranch(const TestRepository &repository)
{
    return repository.git({u"branch"_s, u"--show-current"_s});
}

QString status(const TestRepository &repository)
{
    return repository.git({u"status"_s, u"--porcelain"_s});
}

QString stashes(const TestRepository &repository)
{
    return repository.git({u"stash"_s, u"list"_s});
}

/// Waits until the commits and refs are loaded, with this many local branches.
void waitForBranches(const AppDriver &app, int count)
{
    const auto shown = [&app, heading = u"Branches (%1)"_s.arg(count)] {
        const auto *tree = app.find<QAbstractItemView>(u"refsTree"_s);
        return tree && tree->model()->index(0, 0).data().toString() == heading;
    };
    QTRY_VERIFY(shown());
    QTRY_VERIFY(!app.selectedSubjects().isEmpty() || !app.selectedWorkingRows().isEmpty());
}

/// Picks what happens to the uncommitted changes and goes ahead.
void chooseChanges(const AppDriver &app, const QString &option)
{
    QTRY_VERIFY(app.shows(u"localChangesDialog"_s));
    app.find<QRadioButton>(option)->click();
    app.find<QPushButton>(u"acceptButton"_s)->click();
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
}

void TestCheckout::doubleClickChecksOutBranch()
{
    const TestRepository repository = withTopic();
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);

    QTRY_VERIFY2(app.title().contains(u"(topic)"_s), qPrintable(app.title()));
    QCOMPARE(currentBranch(repository), u"topic"_s);
    QVERIFY(!app.shows(u"localChangesDialog"_s));
}

void TestCheckout::keepsChanges()
{
    const TestRepository repository = withTopic();
    repository.write(u"other.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, u"keepChanges"_s);

    QTRY_COMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(content(repository, u"other.txt"_s), "mine\n");
    QCOMPARE(content(repository, u"shared.txt"_s), "topic\n");
    QCOMPARE(stashes(repository), QString());
}

void TestCheckout::stashesChanges()
{
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, u"stashChanges"_s);

    QTRY_COMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(status(repository), QString());
    QVERIFY2(stashes(repository).startsWith(u"stash@{0}: On main: "_s), qPrintable(stashes(repository)));
    QVERIFY(stashes(repository).contains(u"topic"_s));
    QCOMPARE(repository.git({u"show"_s, u"stash@{0}:shared.txt"_s}), u"mine"_s);
}

void TestCheckout::discardsChangesAfterConfirmation()
{
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    repository.write(u"staged.txt"_s, "mine\n");
    repository.git({u"add"_s, u"staged.txt"_s});
    repository.write(u"untracked.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, u"discardChanges"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    QCOMPARE(currentBranch(repository), u"main"_s);
    const QString text = app.confirmation();
    QVERIFY2(text.contains(u"2 files"_s) && text.contains(u"shared.txt"_s) && text.contains(u"staged.txt"_s), qPrintable(text));
    QVERIFY2(!text.contains(u"untracked.txt"_s), qPrintable(text));
    confirm(app);

    QTRY_COMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(status(repository), u"?? untracked.txt"_s);
    QCOMPARE(content(repository, u"shared.txt"_s), "topic\n");
    QCOMPARE(stashes(repository), QString());
}

void TestCheckout::cancellingLosesNothing_data()
{
    QTest::addColumn<bool>("atConfirmation");
    QTest::addColumn<int>("key");
    QTest::newRow("choice, Escape") << false << int(Qt::Key_Escape);
    QTest::newRow("confirmation, Escape") << true << int(Qt::Key_Escape);
    QTest::newRow("confirmation, Enter") << true << int(Qt::Key_Return);
}

void TestCheckout::cancellingLosesNothing()
{
    QFETCH(const bool, atConfirmation);
    QFETCH(const int, key);
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    if (atConfirmation) {
        chooseChanges(app, u"discardChanges"_s);
        QTRY_VERIFY(!app.confirmation().isEmpty());
    } else {
        QTRY_VERIFY(app.shows(u"localChangesDialog"_s));
    }
    app.press(Qt::Key(key));

    QTRY_VERIFY(!QApplication::activeModalWidget());
    // Were a change running, this would be disabled.
    QVERIFY(app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());
    QCOMPARE(currentBranch(repository), u"main"_s);
    QCOMPARE(content(repository, u"shared.txt"_s), "mine\n");
    QCOMPARE(stashes(repository), QString());
}

void TestCheckout::keptChangesAreNeverOverwritten()
{
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, u"keepChanges"_s);

    QTRY_VERIFY(!failure(app).isEmpty());
    const QString text = failure(app);
    QVERIFY2(text.contains(u"shared.txt"_s) && text.contains(u"would be overwritten"_s), qPrintable(text));
    QVERIFY2(text.contains(u"changes are untouched"_s), qPrintable(text));
    QCOMPARE(currentBranch(repository), u"main"_s);
    QCOMPARE(content(repository, u"shared.txt"_s), "mine\n");
}

void TestCheckout::untrackedAndIgnoredFilesAreNeverOverwritten_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("option");
    for (const auto &file : {u"added.txt"_s, u"built.ignored"_s}) {
        for (const auto &option : {u"keepChanges"_s, u"stashChanges"_s, u"discardChanges"_s}) {
            QTest::addRow("%s, %s", qPrintable(file), qPrintable(option)) << file << option;
        }
    }
}

void TestCheckout::untrackedAndIgnoredFilesAreNeverOverwritten()
{
    QFETCH(const QString, file);
    QFETCH(const QString, option);
    const TestRepository repository = withTopic();
    repository.write(file, "mine\n");
    repository.write(u"other.txt"_s, "staged\n");
    repository.git({u"add"_s, u"other.txt"_s});
    repository.write(u"other.txt"_s, "mine\n");
    const QString before = status(repository);
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, option);
    if (option == u"discardChanges"_s) {
        QTRY_VERIFY(!app.confirmation().isEmpty());
        confirm(app);
    }

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(file), qPrintable(failure(app)));
    QCOMPARE(content(repository, file), "mine\n");
    // The other changes are still there as well, not left in a stash.
    QCOMPARE(currentBranch(repository), u"main"_s);
    QCOMPARE(status(repository), before);
    QCOMPARE(content(repository, u"other.txt"_s), "mine\n");
    QCOMPARE(stashes(repository), QString());
}

void TestCheckout::changesMadeSinceConfirmationAreNotDiscarded()
{
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);
    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, u"discardChanges"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());

    repository.write(u"other.txt"_s, "written meanwhile\n");
    confirm(app);

    QTRY_VERIFY2(failure(app).contains(u"other.txt"_s), qPrintable(failure(app)));
    QCOMPARE(currentBranch(repository), u"main"_s);
    QCOMPARE(content(repository, u"other.txt"_s), "written meanwhile\n");
    QCOMPARE(content(repository, u"shared.txt"_s), "mine\n");
}

void TestCheckout::untrackedFilesNeedNoChoice()
{
    const TestRepository repository = withTopic();
    repository.write(u"untracked.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);

    QTRY_COMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(content(repository, u"untracked.txt"_s), "mine\n");
}

void TestCheckout::unfinishedMergeIsNotStashedAway()
{
    TestRepository repository = withTopic();
    repository.commit(u"Main work"_s);
    repository.git({u"merge"_s, u"--quiet"_s, u"--no-commit"_s, u"topic"_s});
    repository.git({u"branch"_s, u"third"_s, u"main~1"_s});
    const QString before = status(repository);
    AppDriver app({repository.path()});
    waitForBranches(app, 3);

    app.doubleClickRef(u"third"_s);
    chooseChanges(app, u"stashChanges"_s);

    QTRY_VERIFY2(failure(app).contains(u"unfinished"_s), qPrintable(failure(app)));
    QCOMPARE(currentBranch(repository), u"main"_s);
    QCOMPARE(status(repository), before);
    QCOMPARE(repository.id(u"MERGE_HEAD"_s), repository.id(u"topic"_s));
    QCOMPARE(stashes(repository), QString());
}

void TestCheckout::failingHookLeavesStashInPlace()
{
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    repository.setHook(u"post-checkout"_s, "echo hook complaint\nexit 1\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, u"stashChanges"_s);

    // Git has switched by the time this hook runs, so the changes don't belong here.
    QTRY_VERIFY2(failure(app).contains(u"hook complaint"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"stash@{0}"_s), qPrintable(failure(app)));
    QCOMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(status(repository), QString());
    QCOMPARE(repository.git({u"show"_s, u"stash@{0}:shared.txt"_s}), u"mine"_s);
}

void TestCheckout::commitMenuListsBranchesAtCommit()
{
    const TestRepository repository = withTopic();
    repository.git({u"branch"_s, u"a&b"_s, u"topic"_s});
    AppDriver app({repository.path()});
    waitForBranches(app, 3);

    app.openCommitMenu(u"First"_s);
    QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(u"Check Out “main”"_s));
    QVERIFY(app.enabledEntries(u"commitMenu"_s).contains(u"Check Out This Commit (Detached)…"_s));
    app.press(Qt::Key_Escape);

    app.openCommitMenu(u"Topic work"_s);
    const QStringList checkouts = app.enabledEntries(u"commitMenu"_s).filter(u"Check Out"_s);
    QCOMPARE(checkouts, QStringList({u"Check Out “a&b”"_s, u"Check Out “topic”"_s, u"Check Out This Commit (Detached)…"_s}));
    QVERIFY(app.disabledEntries(u"commitMenu"_s).filter(u"Check Out"_s).isEmpty());
    app.choose(u"commitMenu"_s, u"Check Out “a&b”"_s);

    QTRY_COMPARE(currentBranch(repository), u"a&b"_s);
}

void TestCheckout::explainsDetachedCheckout()
{
    const TestRepository repository = withTopic();
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.openCommitMenu(u"Topic work"_s);
    app.choose(u"commitMenu"_s, u"Check Out This Commit (Detached)…"_s);
    QTRY_VERIFY(app.shows(u"detachedDialog"_s));
    const QString text = app.find<QMessageBox>(u"detachedDialog"_s)->informativeText();
    QVERIFY2(text.contains(u"no branch"_s), qPrintable(text));
    QCOMPARE(currentBranch(repository), u"main"_s);
    app.find<QPushButton>(u"acceptButton"_s)->click();

    QTRY_COMPARE(repository.id(), repository.id(u"topic"_s));
    QCOMPARE(currentBranch(repository), QString());
}

void TestCheckout::warnsBeforeLeavingCommitsBehind()
{
    TestRepository repository = withTopic();
    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
    const QString id = repository.commit(u"On no branch"_s);
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    QTRY_VERIFY2(app.confirmation().contains(u"On no branch"_s), qPrintable(app.confirmation()));
    QVERIFY2(app.confirmation().contains(u"1 commit "_s), qPrintable(app.confirmation()));
    app.press(Qt::Key_Return);
    QTRY_VERIFY(!QApplication::activeModalWidget());
    QCOMPARE(repository.id(), id);

    app.doubleClickRef(u"topic"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    confirm(app);
    QTRY_COMPARE(currentBranch(repository), u"topic"_s);
}

void TestCheckout::dialogFindsBranch()
{
    const TestRepository repository = withTopic();
    repository.git({u"branch"_s, u"feature/one"_s});
    repository.git({u"branch"_s, u"feature/two"_s});
    AppDriver app({repository.path()});
    waitForBranches(app, 4);

    app.press(Qt::CTRL | Qt::Key_Period);
    QTRY_VERIFY(app.shows(u"checkoutDialog"_s));
    auto *search = app.find<QLineEdit>(u"branchSearch"_s);
    QTRY_VERIFY(search->hasFocus());
    QTest::keyClicks(search, u"nothing"_s);
    QVERIFY(!app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
    search->clear();
    QTest::keyClicks(search, u"FEAT"_s);
    QCOMPARE(app.find<QListWidget>(u"branchList"_s)->currentItem()->text(), u"feature/one"_s);
    app.press(Qt::Key_Down);
    QCOMPARE(app.find<QListWidget>(u"branchList"_s)->currentItem()->text(), u"feature/two"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(currentBranch(repository), u"feature/two"_s);
}

void TestCheckout::dialogOffersNoCurrentBranch()
{
    const TestRepository repository = withTopic();
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.press(Qt::CTRL | Qt::Key_Period);
    QTRY_VERIFY(app.shows(u"checkoutDialog"_s));
    QTest::keyClicks(app.find<QLineEdit>(u"branchSearch"_s), u"main"_s);

    QVERIFY(!app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
}

namespace
{
/// A clone of withTopic() with only main as a local branch.
TestRepository cloneOfTopic()
{
    const QString path = newTemporaryDirectory() + u"/clone"_s;
    const TestRepository source = withTopic();
    source.git({u"clone"_s, u"--quiet"_s, source.path(), path});
    return TestRepository::at(path);
}

/// Double-clicks origin/topic in the left panel.
void chooseRemoteTopic(const AppDriver &app, int localBranches)
{
    // Close Branches so that only the remote's branches are left to find.
    app.clickRef(u"Branches (%1)"_s.arg(localBranches));
    app.press(Qt::Key_Left);
    app.clickRef(u"origin (2)"_s);
    app.press(Qt::Key_Right);
    app.doubleClickRef(u"topic"_s);
    QTRY_VERIFY(app.shows(u"remoteBranchDialog"_s));
}
}

void TestCheckout::remoteBranchBecomesTrackingBranch()
{
    const TestRepository repository = cloneOfTopic();
    AppDriver app({repository.path()});
    waitForBranches(app, 1);

    chooseRemoteTopic(app, 1);
    QCOMPARE(app.find<QLineEdit>(u"refName"_s)->text(), u"topic"_s);
    QVERIFY(!app.shows(u"useExisting"_s));
    QCOMPARE(currentBranch(repository), u"main"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(repository.git({u"rev-parse"_s, u"--abbrev-ref"_s, u"topic@{upstream}"_s}), u"origin/topic"_s);
}

void TestCheckout::remoteBranchWithExistingLocalBranch_data()
{
    QTest::addColumn<bool>("useExisting");
    QTest::newRow("use it") << true;
    QTest::newRow("create another") << false;
}

void TestCheckout::remoteBranchWithExistingLocalBranch()
{
    QFETCH(const bool, useExisting);
    const TestRepository repository = cloneOfTopic();
    repository.git({u"branch"_s, u"--no-track"_s, u"topic"_s, u"main"_s});
    const QString local = repository.id(u"topic"_s);
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    chooseRemoteTopic(app, 2);
    QVERIFY(app.find<QRadioButton>(u"useExisting"_s)->isChecked());
    QVERIFY(app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
    if (!useExisting) {
        app.find<QRadioButton>(u"createAnother"_s)->click();
        QVERIFY(!app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
        auto *name = app.find<QLineEdit>(u"refName"_s);
        QTRY_VERIFY(name->hasFocus());
        name->selectAll();
        QTest::keyClicks(name, u"another"_s);
    }
    app.find<QPushButton>(u"acceptButton"_s)->click();

    QTRY_COMPARE(currentBranch(repository), useExisting ? u"topic"_s : u"another"_s);
    QCOMPARE(repository.id(), useExisting ? local : repository.id(u"origin/topic"_s));
    // Either way, the existing branch hasn't moved.
    QCOMPARE(repository.id(u"refs/heads/topic"_s), local);
}

void TestCheckout::explainsBranchOfOtherWorktree()
{
    const Fixtures::WithWorktree repositories = Fixtures::linkedWorktree();
    AppDriver app({repositories.main.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"side"_s);

    QTRY_VERIFY(app.shows(u"worktreeExplanation"_s));
    const auto *box = app.find<QMessageBox>(u"worktreeExplanation"_s);
    QVERIFY2(box->informativeText().contains(repositories.linked.path()), qPrintable(box->informativeText()));
    app.press(Qt::Key_Return);
    QTRY_VERIFY(!QApplication::activeModalWidget());
    QCOMPARE(currentBranch(repositories.main), u"main"_s);
}

void TestCheckout::newBranchAsksAboutChanges()
{
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);
    app.clickCommit(u"Topic work"_s);

    app.press(Qt::CTRL | Qt::Key_B);
    QTRY_VERIFY(app.shows(u"refName"_s));
    QTest::keyClicks(app.find<QLineEdit>(u"refName"_s), u"new"_s);
    app.press(Qt::Key_Return);
    chooseChanges(app, u"stashChanges"_s);

    QTRY_COMPARE(currentBranch(repository), u"new"_s);
    QCOMPARE(repository.id(), repository.id(u"topic"_s));
    QVERIFY(!stashes(repository).isEmpty());
}

void TestCheckout::newBranchAtHeadKeepsChanges()
{
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);
    app.clickCommit(u"First"_s);

    app.press(Qt::CTRL | Qt::Key_B);
    QTRY_VERIFY(app.shows(u"refName"_s));
    QTest::keyClicks(app.find<QLineEdit>(u"refName"_s), u"new"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(currentBranch(repository), u"new"_s);
    QCOMPARE(content(repository, u"shared.txt"_s), "mine\n");
}

void TestCheckout::bareRepositoryHasNothingToCheckOut()
{
    const TestRepository source = withTopic();
    const QString path = newTemporaryDirectory() + u"/bare.git"_s;
    source.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, source.path(), path});
    AppDriver app({path});
    waitForBranches(app, 2);

    QVERIFY(!app.menuItem(u"Commands"_s, u"Check Out Branch…"_s)->isEnabled());
    app.openCommitMenu(u"Topic work"_s);
    QCOMPARE(app.disabledEntries(u"commitMenu"_s).filter(u"Check Out"_s).size(), 2);
    app.press(Qt::Key_Escape);
    app.openRefMenu(u"topic"_s);
    QVERIFY(app.disabledEntries(u"refMenu"_s).contains(u"Check Out"_s));
}

void TestCheckout::confirmationNamesEveryFile()
{
    const TestRepository repository = withTopic();
    const QString folder = u"a folder with quite a long name"_s;
    QStringList files{folder + u'/' + folder + u'/' + folder + u"/file"_s};
    for (int i = 0; i < 40; ++i) {
        files << u"file %1"_s.arg(i);
    }
    for (const QString &file : files) {
        repository.write(file, "mine\n");
    }
    repository.git({u"add"_s, u"--all"_s});
    AppDriver app({repository.path()});
    waitForBranches(app, 2);

    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, u"discardChanges"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    const QStringList text = app.confirmation().split(u'\n');
    for (const QString &file : files) {
        QVERIFY2(text.contains(u"• "_s + file), qPrintable(file));
    }
    // The long name can be read to its end.
    const auto *list = app.find<QListWidget>(u"confirmationItems"_s);
    QVERIFY(list->textElideMode() == Qt::ElideNone && list->horizontalScrollBar()->maximum() > 0);
    // The buttons are still in reach.
    const QWidget *dialog = app.find(u"confirmation"_s);
    QVERIFY(dialog->screen()->availableGeometry().contains(dialog->frameGeometry()));
}

void TestCheckout::confirmedFilesEditedAgainAreNotDiscarded()
{
    const TestRepository repository = withTopic();
    repository.write(u"shared.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    waitForBranches(app, 2);
    app.doubleClickRef(u"topic"_s);
    chooseChanges(app, u"discardChanges"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());

    repository.write(u"shared.txt"_s, "MINE\n"); // Even of the same length.
    confirm(app);

    QTRY_VERIFY2(failure(app).contains(u"shared.txt"_s), qPrintable(failure(app)));
    QCOMPARE(currentBranch(repository), u"main"_s);
    QCOMPARE(content(repository, u"shared.txt"_s), "MINE\n");
}

APP_TEST_MAIN(TestCheckout)
#include "test_checkout.moc"
