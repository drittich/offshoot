#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>

using namespace Qt::StringLiterals;

class TestPush : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void quickPushGoesToUpstream();
    void quickPushIgnoresConfigurationThatPushesMore_data();
    void quickPushIgnoresConfigurationThatPushesMore();
    void quickPushWithNothingNewSaysSo();
    void missingUpstreamIsOffered_data();
    void missingUpstreamIsOffered();
    void upstreamOfAnotherNameIsPointedOut_data();
    void upstreamOfAnotherNameIsPointedOut();
    void upstreamThatIsGoneIsPointedOut();
    void dialogPushesChosenBranch();
    void pushingElsewhereKeepsUpstream();
    void detachedHeadLeavesBranchToChoose();
    void dialogPushesChosenTags();
    void rejectedPushOffersPull_data();
    void rejectedPushOffersPull();
    void rejectedPushOfAnotherBranchOffersNoPull();
    void refusalByServerIsExplained();
    void tagInTheWayStopsWholePush();
    void unreachableRemoteShowsOutput();
    void rejectionKeepsClosingWindowOpen();
    void cancelledPushMayHaveArrived();
    void forcePushNeedsConfirmation_data();
    void forcePushNeedsConfirmation();
    void forcePushReplacesRemoteBranch();
    void failedLeaseChangesNothing_data();
    void failedLeaseChangesNothing();
    void forcePushStopsIfLocalBranchChanged();
    void forcePushNeedsKnownRemoteBranch();
    void deletesRemoteBranch();
    void remoteBranchDeletionCanBeDeclined_data();
    void remoteBranchDeletionCanBeDeclined();
    void changedRemoteBranchIsNotDeleted();
    void remoteBranchThatIsGoneIsCleanedUp();
    void remoteCanRefuseDeletion();
    void commitsAndPushes();
    void closingDuringCommitStillPushes();
    void closingDuringCommitWaitsIfPushNeedsAttention_data();
    void closingDuringCommitWaitsIfPushNeedsAttention();
    void rejectedPushKeepsCommit();
    void amendingAndPushingNeverForces();
    void firstCommitCanBePushed();
    void failedCommitIsNotPushed();
    void commitAndPushNeedsBranchAndRemote_data();
    void commitAndPushNeedsBranchAndRemote();
    void rejectionInAnotherRepositoryOffersNoPull();
};

namespace
{
/// A repository on the branch main, its bare remote "origin" and someone else's clone of that.
struct Shared {
    TestRepository repository;
    TestRepository remote;
    TestRepository colleague;
};

/// The branch main follows the remote's unless @p hasUpstream is false.
Shared share(TestRepository repository = Fixtures::linear(), bool hasUpstream = true)
{
    const QString remote = newTemporaryDirectory() + u"/remote.git"_s;
    repository.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, repository.path(), remote});
    repository.git({u"remote"_s, u"add"_s, u"origin"_s, remote});
    repository.git({u"fetch"_s, u"--quiet"_s, u"origin"_s});
    if (hasUpstream) {
        repository.git({u"branch"_s, u"--quiet"_s, u"--set-upstream-to=origin/main"_s});
    }
    const QString clone = newTemporaryDirectory() + u"/colleague"_s;
    repository.git({u"clone"_s, u"--quiet"_s, remote, clone});
    return {repository, TestRepository::at(remote), TestRepository::at(clone)};
}

/// Everything the remote has.
QString refsOf(const TestRepository &repository)
{
    return repository.git({u"for-each-ref"_s, u"--format=%(refname) %(objectname)"_s});
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

void waitUntilLoaded(const AppDriver &app)
{
    const auto canPush = [&app] {
        const QAction *action = app.menuItem(u"Commands"_s, u"Quick Push"_s);
        return action && action->isEnabled();
    };
    QTRY_VERIFY(canPush());
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
}

void openDialog(const AppDriver &app)
{
    app.press(Qt::CTRL | Qt::Key_Up);
    QTRY_VERIFY(app.shows(u"pushDialog"_s));
}

QString chosen(const AppDriver &app, const QString &list)
{
    const auto *box = app.find<QComboBox>(list);
    return box ? box->currentText() : QString();
}

bool canAccept(const AppDriver &app)
{
    const auto *button = app.find<QPushButton>(u"acceptButton"_s);
    return button && button->isEnabled();
}

void accept(const AppDriver &app)
{
    QVERIFY(canAccept(app));
    app.find<QPushButton>(u"acceptButton"_s)->click();
}

/// What the dialog says about the situation.
QString explanation(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"pushNotice"_s);
    return label ? label->text() : QString();
}

bool isTicked(const AppDriver &app, const QString &option)
{
    const auto *box = app.find<QCheckBox>(option);
    return box && box->isEnabled() && box->isChecked();
}

void tickTag(const AppDriver &app, const QString &tag)
{
    const auto *list = app.find<QListWidget>(u"pushTags"_s);
    QVERIFY(list);
    const QList<QListWidgetItem *> items = list->findItems(tag, Qt::MatchExactly);
    QCOMPARE(items.size(), 1);
    items.first()->setCheckState(Qt::Checked);
}

QString upstreamOf(const TestRepository &repository, const QString &branch)
{
    return repository.git({u"for-each-ref"_s, u"--format=%(upstream:short)"_s, u"refs/heads/"_s + branch});
}

/// Someone else pushes to the branch main.
void pushAsColleague(TestRepository &colleague, const QString &subject)
{
    colleague.commit(subject);
    colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"HEAD:refs/heads/main"_s});
}

QString remedy(const AppDriver &app)
{
    const auto *button = app.find<QPushButton>(u"failureRemedy"_s);
    return button ? button->text().remove(u'&') : QString();
}

void createFile(const QString &path)
{
    QVERIFY(QFile(path).open(QIODevice::WriteOnly));
}

QMessageBox *confirmation(const AppDriver &app)
{
    return app.find<QMessageBox>(u"confirmation"_s);
}

void confirm(const AppDriver &app)
{
    auto *button = app.find<QPushButton>(u"confirmButton"_s);
    QVERIFY(button);
    button->click();
}

/// Opens the dialog, ticks the force push and accepts, which leads to the confirmation.
void askForForcePush(const AppDriver &app)
{
    openDialog(app);
    auto *force = app.find<QCheckBox>(u"pushForce"_s);
    QVERIFY(force && force->isEnabled() && !force->isChecked());
    force->click();
    accept(app);
    QTRY_VERIFY(confirmation(app));
}

/// Selects a branch of the remote "origin" in the left panel and presses Delete.
void askToDelete(const AppDriver &app, const QString &branch)
{
    // Close Branches so that only the remote's branch is left to find.
    const auto *tree = app.find<QAbstractItemView>(u"refsTree"_s);
    QVERIFY(tree);
    app.clickRef(tree->model()->index(0, 0).data().toString());
    app.press(Qt::Key_Left);
    const QModelIndexList remotes = tree->model()->match(tree->model()->index(0, 0), Qt::DisplayRole, u"origin ("_s, 1, Qt::MatchStartsWith | Qt::MatchRecursive);
    QCOMPARE(remotes.size(), 1);
    app.clickRef(remotes.first().data().toString());
    app.press(Qt::Key_Right);
    app.clickRef(branch);
    app.press(Qt::Key_Delete);
    QTRY_VERIFY(confirmation(app));
}

/// Adds the branch topic with a commit of its own, only on the remote.
void addTopic(Shared &shared)
{
    shared.colleague.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    shared.colleague.commit(u"On the topic"_s);
    shared.colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"topic"_s});
    shared.repository.git({u"fetch"_s, u"--quiet"_s});
}

bool hasBranch(const TestRepository &repository, const QString &ref)
{
    return !repository.git({u"for-each-ref"_s, ref}).isEmpty();
}

/// Opens the Commit window, in which something is staged, and enters a message.
void prepareCommit(const AppDriver &app, const QString &message)
{
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(app.shows(u"commitWindow"_s));
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
    app.press(Qt::CTRL | Qt::Key_4);
    app.find<QPlainTextEdit>(u"commitMessage"_s)->insertPlainText(message);
    QTRY_VERIFY(app.find<QAbstractButton>(u"commit"_s)->isEnabled());
}

void commitAndPush(const AppDriver &app)
{
    auto *button = app.find<QAbstractButton>(u"commitAndPush"_s);
    QVERIFY(button);
    QTRY_VERIFY(button->isEnabled());
    button->click();
}

void stage(const TestRepository &repository)
{
    repository.write(u"new.txt"_s, "new\n");
    repository.git({u"add"_s, u"new.txt"_s});
}

QString lastSubject(const TestRepository &repository, const QString &revision = u"HEAD"_s)
{
    return repository.git({u"log"_s, u"-1"_s, u"--format=%s"_s, revision});
}

/// Makes the next push wait. It goes on once the file returned exists, and has begun once that file with ".waiting" added does.
QString holdPush(const TestRepository &repository)
{
    const QString marker = newTemporaryDirectory() + u"/continue"_s;
    repository.setHook(u"pre-push"_s,
                       "touch " + marker.toLocal8Bit() + ".waiting\nfor i in $(seq 600); do [ -e " + marker.toLocal8Bit() + " ] && break; sleep 0.05; done\n");
    return marker;
}

constexpr auto quickPush = Qt::CTRL | Qt::SHIFT | Qt::Key_Up;
}

void TestPush::quickPushGoesToUpstream()
{
    auto [repository, remote, colleague] = share();
    repository.commit(u"My work"_s);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY2(app.message().contains(u"“main” was pushed to “origin/main”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(remote.id(u"main"_s), repository.id());
}

void TestPush::quickPushIgnoresConfigurationThatPushesMore_data()
{
    QTest::addColumn<QString>("key");
    QTest::addColumn<QString>("value");
    QTest::newRow("all matching branches") << u"push.default"_s << u"matching"_s;
    QTest::newRow("tags") << u"push.followTags"_s << u"true"_s;
    QTest::newRow("mirror") << u"remote.origin.mirror"_s << u"true"_s;
    QTest::newRow("refspec") << u"remote.origin.push"_s << u"+refs/*:refs/*"_s;
    QTest::newRow("submodules only") << u"push.recurseSubmodules"_s << u"only"_s;
}

void TestPush::quickPushIgnoresConfigurationThatPushesMore()
{
    QFETCH(const QString, key);
    QFETCH(const QString, value);
    TestRepository original = Fixtures::linear();
    original.git({u"branch"_s, u"other"_s});
    auto [repository, remote, colleague] = share(original);
    repository.commit(u"My work"_s);
    repository.git({u"tag"_s, u"--annotate"_s, u"--message=Release"_s, u"v1"_s});
    repository.git({u"branch"_s, u"--force"_s, u"other"_s});
    repository.git({u"branch"_s, u"private"_s});
    repository.git({u"config"_s, key, value});
    // Only main changes.
    const QString expected = refsOf(remote).replace(u"refs/heads/main "_s + remote.id(u"main"_s), u"refs/heads/main "_s + repository.id());
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY2(app.message().contains(u"was pushed"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(refsOf(remote), expected);
}

void TestPush::quickPushWithNothingNewSaysSo()
{
    const auto [repository, remote, colleague] = share();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY2(app.message().contains(u"“origin/main” already has everything on “main”"_s), qPrintable(app.message() + failure(app)));
}

void TestPush::missingUpstreamIsOffered_data()
{
    QTest::addColumn<bool>("isWanted");
    QTest::newRow("accepted") << true;
    QTest::newRow("declined") << false;
}

void TestPush::missingUpstreamIsOffered()
{
    QFETCH(const bool, isWanted);
    auto [repository, remote, colleague] = share();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"My work"_s);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY(app.shows(u"pushDialog"_s));
    QVERIFY2(explanation(app).contains(u"“topic” has no upstream"_s), qPrintable(explanation(app)));
    QVERIFY2(explanation(app).contains(u"will be created"_s), qPrintable(explanation(app)));
    QCOMPARE(chosen(app, u"localBranch"_s), u"topic"_s);
    QCOMPARE(chosen(app, u"remote"_s), u"origin"_s);
    QCOMPARE(chosen(app, u"remoteBranch"_s), u"topic"_s);
    QVERIFY(isTicked(app, u"pushUpstream"_s));
    if (!isWanted) {
        app.find<QCheckBox>(u"pushUpstream"_s)->click();
    }
    accept(app);

    QTRY_VERIFY2(app.message().contains(u"“topic” was pushed to “origin/topic”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(remote.id(u"topic"_s), repository.id());
    QCOMPARE(upstreamOf(repository, u"topic"_s), isWanted ? u"origin/topic"_s : QString());
}

void TestPush::upstreamOfAnotherNameIsPointedOut_data()
{
    QTest::addColumn<QString>("pushDefault");
    QTest::addColumn<bool>("asks");
    QTest::newRow("by default") << u"simple"_s << true;
    QTest::newRow("configured to use it") << u"upstream"_s << false;
}

void TestPush::upstreamOfAnotherNameIsPointedOut()
{
    QFETCH(const QString, pushDefault);
    QFETCH(const bool, asks);
    auto [repository, remote, colleague] = share();
    repository.git({u"config"_s, u"push.default"_s, pushDefault});
    // Git makes a branch started from a remote one follow that, which is easily overlooked.
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s, u"--track"_s, u"origin/main"_s});
    repository.commit(u"My work"_s);
    const QString before = refsOf(remote);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    if (asks) {
        QTRY_VERIFY(app.shows(u"pushDialog"_s));
        QVERIFY2(explanation(app).contains(u"“topic” follows “origin/main”"_s), qPrintable(explanation(app)));
        QCOMPARE(chosen(app, u"remoteBranch"_s), u"main"_s);
        QCOMPARE(refsOf(remote), before);
        accept(app);
    }
    QTRY_VERIFY2(app.message().contains(u"“topic” was pushed to “origin/main”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(remote.id(u"main"_s), repository.id());
}

void TestPush::upstreamThatIsGoneIsPointedOut()
{
    auto [repository, remote, colleague] = share();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.git({u"push"_s, u"--quiet"_s, u"--set-upstream"_s, u"origin"_s, u"topic"_s});
    colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u":refs/heads/topic"_s});
    repository.git({u"fetch"_s, u"--quiet"_s, u"--prune"_s});
    const QString before = refsOf(remote);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY(app.shows(u"pushDialog"_s));
    QVERIFY2(explanation(app).contains(u"“origin/topic” no longer exists"_s), qPrintable(explanation(app)));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(u"pushDialog"_s));
    QCOMPARE(refsOf(remote), before);
}

void TestPush::dialogPushesChosenBranch()
{
    auto [repository, remote, colleague] = share();
    const QString other = newTemporaryDirectory();
    repository.git({u"init"_s, u"--quiet"_s, u"--bare"_s, other});
    repository.git({u"remote"_s, u"add"_s, u"team/fork"_s, other});
    repository.git({u"branch"_s, u"topic"_s, u"HEAD~1"_s});
    const QString before = refsOf(remote);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    QCOMPARE(chosen(app, u"localBranch"_s), u"main"_s);
    QCOMPARE(chosen(app, u"remoteBranch"_s), u"main"_s);
    QCOMPARE(explanation(app), QString());
    // It follows this branch already.
    QVERIFY(!isTicked(app, u"pushUpstream"_s));
    app.find<QComboBox>(u"remote"_s)->setCurrentText(u"team/fork"_s);
    app.find<QComboBox>(u"localBranch"_s)->setCurrentText(u"topic"_s);
    app.find<QComboBox>(u"remote"_s)->setCurrentText(u"team/fork"_s);
    QCOMPARE(chosen(app, u"remoteBranch"_s), u"topic"_s);
    app.find<QComboBox>(u"remoteBranch"_s)->lineEdit()->setText(u"bad name"_s);
    QVERIFY(!canAccept(app));
    app.find<QComboBox>(u"remoteBranch"_s)->lineEdit()->setText(u"mine/topic"_s);
    accept(app);

    QTRY_VERIFY2(app.message().contains(u"“topic” was pushed to “team/fork/mine/topic”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(refsOf(TestRepository::at(other)), u"refs/heads/mine/topic "_s + repository.id(u"topic"_s));
    QCOMPARE(upstreamOf(repository, u"topic"_s), u"team/fork/mine/topic"_s);
    QCOMPARE(refsOf(remote), before);
}

void TestPush::pushingElsewhereKeepsUpstream()
{
    auto [repository, remote, colleague] = share();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    app.find<QComboBox>(u"remoteBranch"_s)->lineEdit()->setText(u"backup"_s);
    QVERIFY(app.find<QCheckBox>(u"pushUpstream"_s)->isEnabled());
    QVERIFY(!isTicked(app, u"pushUpstream"_s));
    accept(app);

    QTRY_VERIFY2(app.message().contains(u"“main” was pushed to “origin/backup”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(upstreamOf(repository, u"main"_s), u"origin/main"_s);
}

void TestPush::detachedHeadLeavesBranchToChoose()
{
    TestRepository original = Fixtures::linear();
    auto [repository, remote, colleague] = share(original);
    repository.commit(u"My work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s, u"HEAD~1"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY(app.shows(u"pushDialog"_s));
    QVERIFY2(explanation(app).contains(u"HEAD is detached"_s), qPrintable(explanation(app)));
    QVERIFY(!canAccept(app));
    app.find<QComboBox>(u"localBranch"_s)->setCurrentText(u"main"_s);
    accept(app);
    QTRY_COMPARE(remote.id(u"main"_s), repository.id(u"main"_s));
}

void TestPush::dialogPushesChosenTags()
{
    auto [repository, remote, colleague] = share();
    repository.commit(u"My work"_s);
    repository.git({u"tag"_s, u"v1"_s});
    repository.git({u"tag"_s, u"--annotate"_s, u"--message=Release"_s, u"v2"_s});
    repository.git({u"tag"_s, u"private"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    tickTag(app, u"v1"_s);
    tickTag(app, u"v2"_s);
    accept(app);

    QTRY_VERIFY2(app.message().contains(u"“main” was pushed to “origin/main”. 2 tags were pushed."_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(remote.id(u"main"_s), repository.id());
    QCOMPARE(remote.git({u"tag"_s}), u"v1\nv2"_s);
    QCOMPARE(remote.id(u"refs/tags/v2"_s), repository.id(u"refs/tags/v2"_s));
}

void TestPush::rejectedPushOffersPull_data()
{
    QTest::addColumn<bool>("isFetched");
    QTest::newRow("unknown commits") << false;
    QTest::newRow("fetched commits") << true;
}

void TestPush::rejectedPushOffersPull()
{
    QFETCH(const bool, isFetched);
    auto [repository, remote, colleague] = share();
    pushAsColleague(colleague, u"From a colleague"_s);
    repository.commit(u"My work"_s);
    if (isFetched) {
        repository.git({u"fetch"_s, u"--quiet"_s});
    }
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"“main” could not be pushed to “origin/main”"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"has commits that"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"[rejected]"_s), qPrintable(failure(app)));
    QCOMPARE(remote.id(u"main"_s), colleague.id());
    QCOMPARE(remedy(app), u"Pull"_s);
    app.find<QPushButton>(u"failureRemedy"_s)->click();

    QTRY_VERIFY2(app.message().contains(u"“origin/main” was merged into “main”"_s), qPrintable(app.message() + failure(app)));
    QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Quick Push"_s)->isEnabled());
    app.press(quickPush);
    QTRY_VERIFY2(app.message().contains(u"was pushed"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(remote.id(u"main"_s), repository.id());
}

void TestPush::rejectedPushOfAnotherBranchOffersNoPull()
{
    auto [repository, remote, colleague] = share();
    pushAsColleague(colleague, u"From a colleague"_s);
    repository.commit(u"My work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    app.find<QComboBox>(u"localBranch"_s)->setCurrentText(u"main"_s);
    accept(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"Check out “main” and pull"_s), qPrintable(failure(app)));
    QCOMPARE(remedy(app), QString());
}

void TestPush::refusalByServerIsExplained()
{
    auto [repository, remote, colleague] = share();
    QFile hook(remote.path(u"hooks/pre-receive"_s));
    QVERIFY(hook.open(QIODevice::WriteOnly));
    hook.write("#!/bin/sh\necho 'main is protected'\nexit 1\n");
    hook.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    hook.close();
    repository.commit(u"My work"_s);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"The remote refused it: pre-receive hook declined"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"main is protected"_s), qPrintable(failure(app)));
    QCOMPARE(remedy(app), QString());
}

void TestPush::tagInTheWayStopsWholePush()
{
    auto [repository, remote, colleague] = share();
    colleague.git({u"tag"_s, u"v1"_s});
    colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"v1"_s});
    repository.commit(u"My work"_s);
    repository.git({u"tag"_s, u"v1"_s});
    const QString before = refsOf(remote);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    tickTag(app, u"v1"_s);
    accept(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"already has another tag “v1”"_s), qPrintable(failure(app)));
    QCOMPARE(remedy(app), QString());
    QCOMPARE(refsOf(remote), before);
}

void TestPush::unreachableRemoteShowsOutput()
{
    auto [repository, remote, colleague] = share();
    repository.commit(u"My work"_s);
    repository.git({u"remote"_s, u"set-url"_s, u"origin"_s, newTemporaryDirectory() + u"/gone"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPush);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"does not appear to be a git repository"_s), qPrintable(failure(app)));
    QCOMPARE(remedy(app), QString());
}

void TestPush::rejectionKeepsClosingWindowOpen()
{
    auto [repository, remote, colleague] = share();
    pushAsColleague(colleague, u"From a colleague"_s);
    repository.commit(u"My work"_s);
    const QString marker = holdPush(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.press(quickPush);
    QTRY_VERIFY(QFile::exists(marker + u".waiting"_s));

    app.window()->close();
    createFile(marker);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY(app.window()->isVisible());
}

void TestPush::cancelledPushMayHaveArrived()
{
    auto [repository, remote, colleague] = share();
    repository.commit(u"My work"_s);
    // The remote has changed, but doesn't answer any more.
    const QString marker = newTemporaryDirectory() + u"/arrived"_s;
    QFile hook(remote.path(u"hooks/post-receive"_s));
    QVERIFY(hook.open(QIODevice::WriteOnly));
    hook.write("#!/bin/sh\ntouch " + marker.toLocal8Bit() + "\nexec sleep 60\n");
    hook.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    hook.close();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.press(quickPush);
    QTRY_VERIFY(QFile::exists(marker));

    app.find<QPushButton>(u"transferCancel"_s)->click();

    QTRY_VERIFY2(app.message().contains(u"“origin” may already have received"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(failure(app), QString());
    QCOMPARE(remote.id(u"main"_s), repository.id());
}

void TestPush::forcePushNeedsConfirmation_data()
{
    QTest::addColumn<int>("key");
    QTest::newRow("enter") << int(Qt::Key_Return);
    QTest::newRow("escape") << int(Qt::Key_Escape);
}

void TestPush::forcePushNeedsConfirmation()
{
    QFETCH(const int, key);
    auto [repository, remote, colleague] = share();
    pushAsColleague(colleague, u"From a colleague"_s);
    repository.git({u"fetch"_s, u"--quiet"_s});
    repository.commit(u"My work"_s);
    const QString before = refsOf(remote);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    askForForcePush(app);

    QVERIFY2(confirmation(app)->text().contains(u"“main”"_s) && confirmation(app)->text().contains(u"“origin/main”"_s),
             qPrintable(confirmation(app)->text()));
    QVERIFY2(confirmation(app)->informativeText().contains(u"1 commit"_s), qPrintable(confirmation(app)->informativeText()));
    QVERIFY2(confirmation(app)->informativeText().contains(u"From a colleague"_s), qPrintable(confirmation(app)->informativeText()));
    app.press(QKeySequence(key));
    QTRY_VERIFY(!confirmation(app));
    QVERIFY(!app.shows(u"transferDialog"_s));
    QCOMPARE(refsOf(remote), before);
}

void TestPush::forcePushReplacesRemoteBranch()
{
    auto [repository, remote, colleague] = share();
    repository.git({u"commit"_s, u"--quiet"_s, u"--amend"_s, u"--message=Better"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    askForForcePush(app);
    confirm(app);

    QTRY_VERIFY2(app.message().contains(u"“main” was pushed to “origin/main”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(remote.id(u"main"_s), repository.id());
}

void TestPush::failedLeaseChangesNothing_data()
{
    QTest::addColumn<bool>("isFetched");
    QTest::newRow("not fetched") << false;
    // This would defeat a lease that relies on the remote-tracking branch.
    QTest::newRow("fetched meanwhile") << true;
}

void TestPush::failedLeaseChangesNothing()
{
    QFETCH(const bool, isFetched);
    auto [repository, remote, colleague] = share();
    repository.git({u"commit"_s, u"--quiet"_s, u"--amend"_s, u"--message=Better"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    askForForcePush(app);

    pushAsColleague(colleague, u"From a colleague"_s);
    if (isFetched) {
        repository.git({u"fetch"_s, u"--quiet"_s});
    }
    const QString before = refsOf(remote);
    confirm(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"“origin/main” has changed"_s), qPrintable(failure(app)));
    QCOMPARE(refsOf(remote), before);
    QCOMPARE(remedy(app), u"Fetch"_s);
    app.find<QPushButton>(u"failureRemedy"_s)->click();
    QTRY_VERIFY(app.subjects().contains(u"From a colleague"_s));
}

void TestPush::forcePushStopsIfLocalBranchChanged()
{
    auto [repository, remote, colleague] = share();
    repository.git({u"commit"_s, u"--quiet"_s, u"--amend"_s, u"--message=Better"_s});
    const QString before = refsOf(remote);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    askForForcePush(app);

    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"HEAD~1"_s});
    confirm(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"“main” has changed since the confirmation"_s), qPrintable(failure(app)));
    QCOMPARE(refsOf(remote), before);
}

void TestPush::forcePushNeedsKnownRemoteBranch()
{
    auto [repository, remote, colleague] = share();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    app.find<QCheckBox>(u"pushForce"_s)->click();
    app.find<QComboBox>(u"remoteBranch"_s)->lineEdit()->setText(u"unknown"_s);

    QVERIFY(!app.find<QCheckBox>(u"pushForce"_s)->isEnabled());
    QVERIFY(!app.find<QCheckBox>(u"pushForce"_s)->isChecked());
}

void TestPush::deletesRemoteBranch()
{
    Shared shared = share();
    addTopic(shared);
    // Git would push these along.
    shared.repository.git({u"tag"_s, u"--annotate"_s, u"--message=Release"_s, u"v1"_s});
    shared.repository.git({u"config"_s, u"push.followTags"_s, u"true"_s});
    AppDriver app({shared.repository.path()});
    waitUntilLoaded(app);

    askToDelete(app, u"topic"_s);

    QVERIFY2(confirmation(app)->text().contains(u"“topic”"_s) && confirmation(app)->text().contains(u"“origin”"_s), qPrintable(confirmation(app)->text()));
    QVERIFY2(confirmation(app)->informativeText().contains(u"On the topic"_s), qPrintable(confirmation(app)->informativeText()));
    confirm(app);
    QTRY_VERIFY2(app.message().contains(u"“topic” was deleted on “origin”"_s), qPrintable(app.message() + failure(app)));
    QVERIFY(!hasBranch(shared.remote, u"refs/heads/topic"_s));
    QVERIFY(!hasBranch(shared.repository, u"refs/remotes/origin/topic"_s));
    QCOMPARE(shared.remote.git({u"tag"_s}), QString());
}

void TestPush::remoteBranchDeletionCanBeDeclined_data()
{
    forcePushNeedsConfirmation_data();
}

void TestPush::remoteBranchDeletionCanBeDeclined()
{
    QFETCH(const int, key);
    Shared shared = share();
    addTopic(shared);
    const QString before = refsOf(shared.remote);
    AppDriver app({shared.repository.path()});
    waitUntilLoaded(app);

    askToDelete(app, u"topic"_s);
    app.press(QKeySequence(key));

    QTRY_VERIFY(!confirmation(app));
    QVERIFY(!app.shows(u"transferDialog"_s));
    QCOMPARE(refsOf(shared.remote), before);
}

void TestPush::changedRemoteBranchIsNotDeleted()
{
    Shared shared = share();
    addTopic(shared);
    AppDriver app({shared.repository.path()});
    waitUntilLoaded(app);
    askToDelete(app, u"topic"_s);

    shared.colleague.commit(u"More"_s);
    shared.colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"topic"_s});
    const QString before = refsOf(shared.remote);
    confirm(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"“origin/topic” has changed"_s), qPrintable(failure(app)));
    QCOMPARE(remedy(app), u"Fetch"_s);
    QCOMPARE(refsOf(shared.remote), before);
}

void TestPush::remoteBranchThatIsGoneIsCleanedUp()
{
    Shared shared = share();
    addTopic(shared);
    AppDriver app({shared.repository.path()});
    waitUntilLoaded(app);
    askToDelete(app, u"topic"_s);

    shared.colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u":refs/heads/topic"_s});
    confirm(app);

    QTRY_VERIFY2(app.message().contains(u"“topic” had already been deleted on “origin”"_s), qPrintable(app.message() + failure(app)));
    QVERIFY(!hasBranch(shared.repository, u"refs/remotes/origin/topic"_s));
}

void TestPush::remoteCanRefuseDeletion()
{
    Shared shared = share();
    AppDriver app({shared.repository.path()});
    waitUntilLoaded(app);

    // The remote's current branch.
    askToDelete(app, u"main"_s);
    confirm(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"The remote refused it:"_s), qPrintable(failure(app)));
    QVERIFY(hasBranch(shared.remote, u"refs/heads/main"_s));
}

void TestPush::commitsAndPushes()
{
    const auto [repository, remote, colleague] = share();
    stage(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    prepareCommit(app, u"My work"_s);

    commitAndPush(app);

    QTRY_VERIFY2(app.message().contains(u"“main” was pushed to “origin/main”"_s), qPrintable(app.message() + failure(app)));
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QCOMPARE(lastSubject(remote, u"main"_s), u"My work"_s);
}

void TestPush::rejectedPushKeepsCommit()
{
    auto [repository, remote, colleague] = share();
    pushAsColleague(colleague, u"From a colleague"_s);
    stage(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    prepareCommit(app, u"My work"_s);

    commitAndPush(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"The commit was created, but “main” could not be pushed to “origin/main”"_s), qPrintable(failure(app)));
    QCOMPARE(remedy(app), u"Pull"_s);
    QCOMPARE(lastSubject(repository), u"My work"_s);
    QCOMPARE(remote.id(u"main"_s), colleague.id());
}

void TestPush::amendingAndPushingNeverForces()
{
    const auto [repository, remote, colleague] = share();
    repository.git({u"tag"_s, u"before"_s});
    stage(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    prepareCommit(app, u"Not used"_s);
    app.find<QCheckBox>(u"amend"_s)->click();
    QTRY_COMPARE(app.find<QPlainTextEdit>(u"commitMessage"_s)->toPlainText(), u"Commit 3"_s);
    QTRY_VERIFY(app.find<QAbstractButton>(u"commitAndPush"_s)->isEnabled());

    commitAndPush(app);
    QTRY_VERIFY(confirmation(app));
    confirm(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"The commit was amended, but"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"force push"_s), qPrintable(failure(app)));
    QVERIFY(repository.id() != repository.id(u"before"_s));
    QCOMPARE(remote.id(u"main"_s), repository.id(u"before"_s));
}

void TestPush::firstCommitCanBePushed()
{
    const TestRepository repository;
    const QString path = newTemporaryDirectory();
    repository.git({u"init"_s, u"--quiet"_s, u"--bare"_s, path});
    repository.git({u"remote"_s, u"add"_s, u"origin"_s, path});
    stage(repository);
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.workingRows().isEmpty());
    prepareCommit(app, u"First"_s);

    commitAndPush(app);

    QTRY_VERIFY(app.shows(u"pushDialog"_s));
    QVERIFY2(explanation(app).startsWith(u"The commit was created."_s), qPrintable(explanation(app)));
    QCOMPARE(chosen(app, u"localBranch"_s), u"main"_s);
    accept(app);
    QTRY_VERIFY2(app.message().contains(u"“main” was pushed to “origin/main”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(lastSubject(TestRepository::at(path), u"main"_s), u"First"_s);
    QCOMPARE(upstreamOf(repository, u"main"_s), u"origin/main"_s);
}

void TestPush::failedCommitIsNotPushed()
{
    auto [repository, remote, colleague] = share();
    repository.git({u"tag"_s, u"before"_s});
    repository.commit(u"Not pushed yet"_s);
    stage(repository);
    repository.setHook(u"pre-commit"_s, "echo 'not good enough'\nexit 1\n");
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    prepareCommit(app, u"My work"_s);

    commitAndPush(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"The commit could not be created"_s), qPrintable(failure(app)));
    QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Quick Push"_s)->isEnabled());
    QCOMPARE(remote.id(u"main"_s), repository.id(u"before"_s));
}

void TestPush::commitAndPushNeedsBranchAndRemote_data()
{
    QTest::addColumn<bool>("isDetached");
    QTest::newRow("detached HEAD") << true;
    QTest::newRow("no remote") << false;
}

void TestPush::commitAndPushNeedsBranchAndRemote()
{
    QFETCH(const bool, isDetached);
    const auto [repository, remote, colleague] = share();
    if (isDetached) {
        repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
    } else {
        repository.git({u"remote"_s, u"remove"_s, u"origin"_s});
    }
    stage(repository);
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());

    prepareCommit(app, u"My work"_s);

    QVERIFY(app.find<QAbstractButton>(u"commit"_s)->isEnabled());
    QVERIFY(!app.find<QAbstractButton>(u"commitAndPush"_s)->isEnabled());
}

void TestPush::rejectionInAnotherRepositoryOffersNoPull()
{
    auto [repository, remote, colleague] = share();
    pushAsColleague(colleague, u"From a colleague"_s);
    repository.commit(u"My work"_s);
    const auto [other, otherRemote, otherColleague] = share();
    const QString marker = holdPush(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.press(quickPush);
    QTRY_VERIFY(QFile::exists(marker + u".waiting"_s));

    app.window()->openRepository(other.path());
    QTRY_VERIFY(!app.subjects().contains(u"My work"_s));
    QTRY_VERIFY(!app.subjects().isEmpty());
    createFile(marker);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"[rejected]"_s), qPrintable(failure(app)));
    QCOMPARE(remedy(app), QString());
}

void TestPush::closingDuringCommitStillPushes()
{
    const auto [repository, remote, colleague] = share();
    stage(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    prepareCommit(app, u"My work"_s);
    const QString marker = holdPush(repository);
    repository.hold();
    commitAndPush(app);
    QTRY_VERIFY(repository.isHolding());

    app.window()->close();
    repository.release();

    QTRY_VERIFY2(QFile::exists(marker + u".waiting"_s), "Nothing was pushed");
    QVERIFY(app.shows(u"mainWindow"_s));
    QVERIFY2(app.message().contains(u"will close"_s), qPrintable(app.message()));
    QVERIFY(QFile(marker).open(QIODevice::WriteOnly));
    QTRY_VERIFY(!app.shows(u"mainWindow"_s));
    QCOMPARE(lastSubject(remote, u"main"_s), u"My work"_s);
}

void TestPush::closingDuringCommitWaitsIfPushNeedsAttention_data()
{
    QTest::addColumn<bool>("hasUpstream");
    QTest::newRow("rejected") << true;
    QTest::newRow("no upstream") << false;
}

void TestPush::closingDuringCommitWaitsIfPushNeedsAttention()
{
    QFETCH(const bool, hasUpstream);
    auto [repository, remote, colleague] = share(Fixtures::linear(), hasUpstream);
    pushAsColleague(colleague, u"From a colleague"_s);
    stage(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    prepareCommit(app, u"My work"_s);
    repository.hold();
    commitAndPush(app);
    QTRY_VERIFY(repository.isHolding());

    app.window()->close();
    repository.release();

    const QString dialog = hasUpstream ? u"failureDialog"_s : u"pushDialog"_s;
    QTRY_VERIFY2(app.shows(dialog), "Nothing told about the push");
    QVERIFY(app.shows(u"mainWindow"_s));
    QVERIFY2(!app.message().contains(u"will close"_s), qPrintable(app.message()));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(dialog));

    // It doesn't close later by itself, but does when asked again.
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.subjects().value(0), u"My work"_s);
    QVERIFY(app.shows(u"mainWindow"_s));
    app.window()->close();
    QVERIFY(!app.shows(u"mainWindow"_s));
}

APP_TEST_MAIN(TestPush)
#include "test_push.moc"
