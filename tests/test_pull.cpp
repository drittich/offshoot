#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>

using namespace Qt::StringLiterals;

class TestPull : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void quickPullFastForwards();
    void quickPullMergesDivergedBranch();
    void quickPullFollowsGitConfiguration_data();
    void quickPullFollowsGitConfiguration();
    void quickPullOnlyFastForwardsIfConfigured_data();
    void quickPullOnlyFastForwardsIfConfigured();
    void onlyFastForwardingStillPulls();
    void quickPullMergesAlwaysIfConfigured_data();
    void quickPullMergesAlwaysIfConfigured();
    void quickPullFromLocalUpstream_data();
    void quickPullFromLocalUpstream();
    void dialogSuggestsUpstream();
    void dialogPullsBranchNotSeenBefore();
    void dialogRebases();
    void dialogOnlyFetches();
    void dialogRefusesBadBranchName();
    void cancellingDialogChangesNothing();
    void conflictsGoThroughNotice_data();
    void conflictsGoThroughNotice();
    void uncommittedChangesInTheWayOfMerge();
    void uncommittedChangesBlockRebase();
    void unrelatedChangesDontBlockFastForward_data();
    void unrelatedChangesDontBlockFastForward();
    void missingUpstreamIsExplained();
    void upstreamDeletedOnRemoteIsExplained();
    void detachedHeadIsExplained();
    void unfinishedMergeIsExplained();
    void defaultActionPullsUntilChosen();
    void defaultActionIsRemembered_data();
    void defaultActionIsRemembered();
    void rebaseAsksBeforeFlatteningMerges();
    void rebaseAsksIfRemoteBranchWasRewritten();
    void cancelledFetchMergesNothing();
    void closingDuringFetchMergesNothing();
    void switchingBranchDuringFetchMergesNothing();
};

namespace
{
/// Someone else's clone of the repository's remote.
TestRepository addColleague(const TestRepository &repository, const QString &remote = u"origin"_s)
{
    const QString path = newTemporaryDirectory() + u"/remote.git"_s;
    repository.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, repository.path(), path});
    repository.git({u"remote"_s, u"add"_s, remote, path});
    repository.git({u"fetch"_s, u"--quiet"_s, remote});
    const QString clone = newTemporaryDirectory() + u"/colleague"_s;
    repository.git({u"clone"_s, u"--quiet"_s, path, clone});
    return TestRepository::at(clone);
}

void follow(const TestRepository &repository, const QString &upstream = u"origin/main"_s)
{
    repository.git({u"branch"_s, u"--quiet"_s, u"--set-upstream-to="_s + upstream});
}

void push(TestRepository &colleague, const QString &subject)
{
    colleague.commit(subject);
    colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"HEAD"_s});
}

/// The subjects from HEAD back to the root, without following merged branches.
QStringList history(const TestRepository &repository)
{
    return repository.git({u"log"_s, u"--first-parent"_s, u"--format=%s"_s}).split(u'\n');
}

/// Waits until the commits, the refs and what depends on them are loaded.
void waitUntilLoaded(const AppDriver &app)
{
    const auto isLoaded = [&app] {
        const auto *tree = app.find<QAbstractItemView>(u"refsTree"_s);
        const QAction *fetch = app.menuItem(u"Commands"_s, u"Quick Fetch"_s);
        return tree && tree->model()->rowCount() > 0 && fetch && fetch->isEnabled();
    };
    QTRY_VERIFY(isLoaded());
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

/// Every local branch, HEAD, and every uncommitted change.
QString localState(const TestRepository &repository)
{
    return repository.git({u"for-each-ref"_s, u"refs/heads"_s}) + u'\n' + repository.git({u"rev-parse"_s, u"--symbolic-full-name"_s, u"HEAD"_s})
        + repository.git({u"status"_s, u"--porcelain"_s}) + repository.git({u"diff"_s, u"HEAD"_s});
}

/// A repository and its remote, whose branches main each have a commit of their own.
struct Diverged {
    TestRepository repository;
    TestRepository colleague;
};

Diverged diverged(bool isConflicting = false)
{
    TestRepository repository = Fixtures::linear(1);
    repository.write(u"shared.txt"_s, "original\n");
    repository.commit(u"Shared"_s);
    TestRepository colleague = addColleague(repository);
    follow(repository);
    if (isConflicting) {
        colleague.write(u"shared.txt"_s, "theirs\n");
        repository.write(u"shared.txt"_s, "mine\n");
    }
    push(colleague, u"From a colleague"_s);
    repository.commit(u"My work"_s);
    return {repository, colleague};
}

void openDialog(const AppDriver &app)
{
    app.press(Qt::CTRL | Qt::Key_Down);
    QTRY_VERIFY(app.shows(u"pullDialog"_s));
}

void choose(const AppDriver &app, const QString &option)
{
    auto *button = app.find<QRadioButton>(option);
    QVERIFY2(button && button->isEnabled(), qPrintable(option));
    button->click();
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
    const auto *label = app.find<QLabel>(u"pullNotice"_s);
    return label ? label->text() : QString();
}

QStringList listed(const AppDriver &app, const QString &name)
{
    const auto *list = app.find<QListWidget>(name);
    QStringList items;
    for (int row = 0; list && row < list->count(); ++row) {
        items << list->item(row)->text();
    }
    return items;
}

QString notice(const AppDriver &app)
{
    const auto *widget = app.find<KMessageWidget>(u"operationNotice"_s);
    return widget ? widget->text() : QString();
}

/// One of the notice's buttons if it can be pressed, or null.
QToolButton *noticeButton(const AppDriver &app, const QString &text)
{
    const auto *widget = app.find<KMessageWidget>(u"operationNotice"_s);
    const QList<QToolButton *> buttons = widget ? widget->findChildren<QToolButton *>() : QList<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (button->isVisible() && button->isEnabled() && KLocalizedString::removeAcceleratorMarker(button->text()) == text) {
            return button;
        }
    }
    return nullptr;
}

/// Makes the next fetch wait. It goes on once the file returned exists, and has begun once that file with ".waiting" added does.
QString holdFetch(const TestRepository &repository)
{
    const QString marker = newTemporaryDirectory() + u"/continue"_s;
    const QString stub = marker + u".sh"_s;
    QFile file(stub);
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("Could not write a stub");
    }
    file.write("#!/bin/sh\ntouch " + marker.toLocal8Bit() + ".waiting\nfor i in $(seq 600); do [ -e " + marker.toLocal8Bit()
               + " ] && break; sleep 0.05; done\nexec git-upload-pack \"$@\"\n");
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    repository.git({u"config"_s, u"remote.origin.uploadpack"_s, stub});
    return marker;
}

void createFile(const QString &path)
{
    QVERIFY(QFile(path).open(QIODevice::WriteOnly));
}

constexpr auto quickPull = Qt::CTRL | Qt::SHIFT | Qt::Key_P;
}

void TestPull::quickPullFastForwards()
{
    const TestRepository repository = Fixtures::linear();
    TestRepository colleague = addColleague(repository);
    follow(repository);
    push(colleague, u"From a colleague"_s);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY2(app.message().contains(u"“main” was fast-forwarded to “origin/main”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(repository.id(), colleague.id());
    QTRY_COMPARE(app.subjects().value(0), u"From a colleague"_s);
}

void TestPull::quickPullMergesDivergedBranch()
{
    TestRepository repository = Fixtures::linear();
    TestRepository colleague = addColleague(repository);
    follow(repository);
    push(colleague, u"From a colleague"_s);
    repository.commit(u"My work"_s);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY2(app.message().contains(u"“origin/main” was merged into “main”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(repository.id(u"HEAD^2"_s), colleague.id());
    QCOMPARE(history(repository), QStringList({u"Merge remote-tracking branch 'origin/main'"_s, u"My work"_s, u"Commit 3"_s, u"Commit 2"_s, u"Commit 1"_s}));
}

void TestPull::quickPullFollowsGitConfiguration_data()
{
    QTest::addColumn<QString>("pull");
    QTest::addColumn<QString>("branch");
    QTest::addColumn<bool>("rebases");
    QTest::newRow("merge") << u"false"_s << QString() << false;
    QTest::newRow("rebase") << u"true"_s << QString() << true;
    QTest::newRow("kind of rebase") << u"interactive"_s << QString() << true;
    QTest::newRow("branch rebases") << QString() << u"true"_s << true;
    QTest::newRow("branch merges") << u"true"_s << u"false"_s << false;
}

void TestPull::quickPullFollowsGitConfiguration()
{
    QFETCH(const QString, pull);
    QFETCH(const QString, branch);
    QFETCH(const bool, rebases);
    const auto [repository, colleague] = diverged();
    if (!pull.isEmpty()) {
        repository.git({u"config"_s, u"pull.rebase"_s, pull});
    }
    if (!branch.isEmpty()) {
        repository.git({u"config"_s, u"branch.main.rebase"_s, branch});
    }
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY2(app.message().contains(rebases ? u"“main” was rebased onto “origin/main”"_s : u"was merged into “main”"_s),
                 qPrintable(app.message() + failure(app)));
    QCOMPARE(history(repository).first(2),
             rebases ? QStringList({u"My work"_s, u"From a colleague"_s}) : QStringList({u"Merge remote-tracking branch 'origin/main'"_s, u"My work"_s}));
}

void TestPull::dialogSuggestsUpstream()
{
    const TestRepository repository = Fixtures::linear();
    addColleague(repository, u"origin"_s);
    TestRepository colleague = addColleague(repository, u"team/fork"_s);
    colleague.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"next"_s});
    push(colleague, u"From a colleague"_s);
    repository.git({u"fetch"_s, u"--quiet"_s, u"team/fork"_s});
    follow(repository, u"team/fork/next"_s);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);

    QCOMPARE(app.find<QComboBox>(u"remote"_s)->currentText(), u"team/fork"_s);
    QCOMPARE(app.find<QComboBox>(u"remoteBranch"_s)->currentText(), u"next"_s);
    QVERIFY(app.find<QRadioButton>(u"pullMerge"_s)->isChecked());
    QCOMPARE(explanation(app), QString());
    // Another remote has other branches.
    app.find<QComboBox>(u"remote"_s)->setCurrentText(u"origin"_s);
    QCOMPARE(app.find<QComboBox>(u"remoteBranch"_s)->currentText(), u"main"_s);
    QCOMPARE(app.find<QComboBox>(u"remoteBranch"_s)->count(), 1);
    app.find<QComboBox>(u"remote"_s)->setCurrentText(u"team/fork"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(repository.id(), colleague.id());
}

void TestPull::dialogPullsBranchNotSeenBefore()
{
    const TestRepository repository = Fixtures::linear();
    TestRepository colleague = addColleague(repository);
    follow(repository);
    push(colleague, u"On main"_s);
    colleague.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"new/topic"_s, u"HEAD~1"_s});
    push(colleague, u"On the topic"_s);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    app.find<QComboBox>(u"remoteBranch"_s)->lineEdit()->setText(u"new/topic"_s);
    accept(app);

    QTRY_VERIFY2(app.message().contains(u"fast-forwarded to “origin/new/topic”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(repository.id(), colleague.id());
}

void TestPull::dialogRebases()
{
    const auto [repository, colleague] = diverged();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    choose(app, u"pullRebase"_s);
    accept(app);

    QTRY_VERIFY2(app.message().contains(u"“main” was rebased onto “origin/main”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(history(repository), QStringList({u"My work"_s, u"From a colleague"_s, u"Shared"_s, u"Commit 1"_s}));
}

void TestPull::dialogOnlyFetches()
{
    const auto [repository, colleague] = diverged();
    const QString before = localState(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    choose(app, u"pullFetchOnly"_s);
    QVERIFY(!app.find<QComboBox>(u"remoteBranch"_s)->isEnabled());
    accept(app);

    QTRY_VERIFY(app.subjects().contains(u"From a colleague"_s));
    QCOMPARE(localState(repository), before);
}

void TestPull::dialogRefusesBadBranchName()
{
    const auto [repository, colleague] = diverged();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    auto *branch = app.find<QComboBox>(u"remoteBranch"_s)->lineEdit();
    branch->setText(u"main:refs/heads/main"_s);

    QVERIFY(!canAccept(app));
    QVERIFY(app.find<QLabel>(u"branchProblem"_s)->text().contains(u"can’t contain “:”"_s));
    branch->clear();
    QVERIFY(!canAccept(app));
    // It doesn't matter for a fetch.
    choose(app, u"pullFetchOnly"_s);
    QVERIFY(canAccept(app));
}

void TestPull::cancellingDialogChangesNothing()
{
    const auto [repository, colleague] = diverged();
    const QString before = repository.git({u"for-each-ref"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    app.press(Qt::Key_Escape);

    QTRY_VERIFY(!app.shows(u"pullDialog"_s));
    QVERIFY(!app.shows(u"transferDialog"_s));
    QCOMPARE(repository.git({u"for-each-ref"_s}), before);
}

void TestPull::conflictsGoThroughNotice_data()
{
    QTest::addColumn<bool>("rebase");
    QTest::newRow("merge") << false;
    QTest::newRow("rebase") << true;
}

void TestPull::conflictsGoThroughNotice()
{
    QFETCH(const bool, rebase);
    const auto [repository, colleague] = diverged(true);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    choose(app, rebase ? u"pullRebase"_s : u"pullMerge"_s);
    accept(app);

    QTRY_VERIFY(noticeButton(app, u"Resolve Conflicts…"_s));
    QVERIFY2(notice(app).contains(u"origin/main"_s), qPrintable(notice(app)));
    QCOMPARE(failure(app), QString());
    repository.write(u"shared.txt"_s, "both\n");
    repository.git({u"add"_s, u"shared.txt"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(noticeButton(app, u"Continue"_s));
    noticeButton(app, u"Continue"_s)->click();

    QTRY_VERIFY(notice(app).isEmpty());
    QCOMPARE(history(repository).first(2),
             rebase ? QStringList({u"My work"_s, u"From a colleague"_s}) : QStringList({u"Merge remote-tracking branch 'origin/main'"_s, u"My work"_s}));
    QCOMPARE(repository.git({u"show"_s, u"HEAD:shared.txt"_s}), u"both"_s);
}

void TestPull::uncommittedChangesInTheWayOfMerge()
{
    const TestRepository repository = Fixtures::linear();
    TestRepository colleague = addColleague(repository);
    follow(repository);
    colleague.write(u"shared.txt"_s, "theirs\n");
    push(colleague, u"From a colleague"_s);
    repository.write(u"shared.txt"_s, "mine\n");
    repository.git({u"add"_s, u"shared.txt"_s});
    const QString before = localState(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"“origin/main” could not be merged into “main”"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"shared.txt"_s), qPrintable(failure(app)));
    QCOMPARE(localState(repository), before);
    // What was fetched stays.
    QCOMPARE(repository.id(u"origin/main"_s), colleague.id());
}

void TestPull::uncommittedChangesBlockRebase()
{
    const auto [repository, colleague] = diverged();
    repository.git({u"config"_s, u"rebase.autoStash"_s, u"true"_s});
    repository.write(u"shared.txt"_s, "unfinished\n");
    const QString before = localState(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    choose(app, u"pullRebase"_s);
    accept(app);

    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));
    QCOMPARE(listed(app, u"uncommittedFiles"_s), QStringList{u"shared.txt"_s});
    QVERIFY(!canAccept(app));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(u"rebaseDialog"_s));
    QCOMPARE(localState(repository), before);
}

void TestPull::unrelatedChangesDontBlockFastForward_data()
{
    QTest::addColumn<bool>("rebase");
    QTest::newRow("merge") << false;
    QTest::newRow("rebase") << true;
}

void TestPull::unrelatedChangesDontBlockFastForward()
{
    QFETCH(const bool, rebase);
    TestRepository repository = Fixtures::linear();
    repository.write(u"shared.txt"_s, "original\n");
    repository.commit(u"Shared"_s);
    TestRepository colleague = addColleague(repository);
    follow(repository);
    push(colleague, u"From a colleague"_s);
    repository.write(u"shared.txt"_s, "unfinished\n");
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    openDialog(app);
    choose(app, rebase ? u"pullRebase"_s : u"pullMerge"_s);
    accept(app);

    QTRY_VERIFY2(app.message().contains(u"was fast-forwarded"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(repository.id(), colleague.id());
    QCOMPARE(repository.git({u"diff"_s, u"--name-only"_s}), u"shared.txt"_s);
}

void TestPull::missingUpstreamIsExplained()
{
    TestRepository repository = Fixtures::linear();
    TestRepository colleague = addColleague(repository);
    push(colleague, u"From a colleague"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY(app.shows(u"pullDialog"_s));
    QVERIFY2(explanation(app).contains(u"“topic” has no upstream"_s), qPrintable(explanation(app)));
    // The remote has no branch of that name either, so there is nothing to suggest.
    QCOMPARE(app.find<QComboBox>(u"remoteBranch"_s)->currentText(), QString());
    QVERIFY(!canAccept(app));
    app.find<QComboBox>(u"remoteBranch"_s)->setCurrentText(u"main"_s);
    accept(app);
    QTRY_COMPARE(repository.id(u"topic"_s), colleague.id());
}

void TestPull::upstreamDeletedOnRemoteIsExplained()
{
    const TestRepository repository = Fixtures::linear();
    TestRepository colleague = addColleague(repository);
    colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"HEAD:refs/heads/old"_s});
    repository.git({u"fetch"_s, u"--quiet"_s, u"origin"_s});
    follow(repository, u"origin/old"_s);
    colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u":refs/heads/old"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"“origin” has no branch “old”"_s), qPrintable(failure(app)));
}

void TestPull::detachedHeadIsExplained()
{
    const TestRepository repository = Fixtures::detachedHead();
    TestRepository colleague = addColleague(repository);
    colleague.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"next"_s, u"origin/main"_s});
    push(colleague, u"From a colleague"_s);
    const QString before = repository.id();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY(app.shows(u"pullDialog"_s));
    QVERIFY2(explanation(app).contains(u"HEAD is detached"_s), qPrintable(explanation(app)));
    QVERIFY(!app.find<QRadioButton>(u"pullMerge"_s)->isEnabled());
    QVERIFY(!app.find<QRadioButton>(u"pullRebase"_s)->isEnabled());
    QVERIFY(app.find<QRadioButton>(u"pullFetchOnly"_s)->isChecked());
    accept(app);
    QTRY_VERIFY(app.subjects().contains(u"From a colleague"_s));
    QCOMPARE(repository.id(), before);
}

void TestPull::unfinishedMergeIsExplained()
{
    const auto [repository, colleague] = diverged(true);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.press(quickPull);
    QTRY_VERIFY(noticeButton(app, u"Resolve Conflicts…"_s));

    app.press(quickPull);

    QTRY_VERIFY(app.shows(u"pullDialog"_s));
    QVERIFY2(explanation(app).contains(u"unfinished"_s), qPrintable(explanation(app)));
    QVERIFY(!app.find<QRadioButton>(u"pullMerge"_s)->isEnabled());
}

void TestPull::defaultActionPullsUntilChosen()
{
    const auto [repository, colleague] = diverged();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(Qt::Key_F8);

    QTRY_VERIFY2(app.message().contains(u"“origin/main” was merged into “main”"_s), qPrintable(app.message() + failure(app)));
}

void TestPull::defaultActionIsRemembered_data()
{
    QTest::addColumn<QString>("option");
    QTest::addColumn<QStringList>("expected");
    QTest::newRow("merge") << u"pullMerge"_s << QStringList({u"Merge remote-tracking branch 'origin/main'"_s, u"My work"_s});
    QTest::newRow("rebase") << u"pullRebase"_s << QStringList({u"My work"_s, u"Later"_s});
    QTest::newRow("fetch") << u"pullFetchOnly"_s << QStringList({u"My work"_s, u"Shared"_s});
}

void TestPull::defaultActionIsRemembered()
{
    QFETCH(const QString, option);
    QFETCH(const QStringList, expected);
    auto [repository, colleague] = diverged();
    // The user's own choice wins over Git's configuration.
    repository.git({u"config"_s, u"pull.rebase"_s, option == u"pullMerge"_s ? u"true"_s : u"false"_s});
    const QString mine = repository.id();
    {
        AppDriver app({repository.path()});
        waitUntilLoaded(app);
        openDialog(app);
        choose(app, option);
        app.find<QCheckBox>(u"pullDefault"_s)->click();
        accept(app);
        QTRY_COMPARE(repository.id(u"origin/main"_s), colleague.id());
        QTRY_VERIFY(option == u"pullFetchOnly"_s || !app.message().isEmpty());
        QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Quick Fetch"_s)->isEnabled());
    }
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, mine});
    push(colleague, u"Later"_s);

    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.press(Qt::Key_F8);

    QTRY_COMPARE(repository.id(u"origin/main"_s), colleague.id());
    QTRY_COMPARE(history(repository).first(2), expected);
    QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Pull…"_s)->isEnabled());
    openDialog(app);
    QVERIFY(app.find<QRadioButton>(option)->isChecked());
}

void TestPull::rebaseAsksBeforeFlatteningMerges()
{
    auto [repository, colleague] = diverged();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s, u"HEAD~1"_s});
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"merge"_s, u"--quiet"_s, u"--no-edit"_s, u"topic"_s});
    repository.git({u"config"_s, u"pull.rebase"_s, u"true"_s});
    const QString before = localState(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));
    QCOMPARE(listed(app, u"movedCommits"_s).size(), 2);
    QCOMPARE(localState(repository), before);
    app.press(Qt::Key_Return);
    QTRY_VERIFY2(app.message().contains(u"was rebased"_s), qPrintable(app.message() + failure(app)));
}

void TestPull::rebaseAsksIfRemoteBranchWasRewritten()
{
    auto [repository, colleague] = diverged();
    repository.git({u"pull"_s, u"--quiet"_s, u"--rebase"_s});
    colleague.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"HEAD~1"_s});
    colleague.commit(u"Instead"_s);
    colleague.git({u"push"_s, u"--quiet"_s, u"--force"_s, u"origin"_s, u"main"_s});
    repository.git({u"config"_s, u"pull.rebase"_s, u"true"_s});
    const QString before = localState(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));
    const QStringList moved = listed(app, u"movedCommits"_s);
    QCOMPARE(moved.size(), 2);
    QVERIFY(moved.first().endsWith(u"From a colleague"_s));
    QVERIFY2(app.shows(u"rewrittenWarning"_s), "The dialog should say why it asks");
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(u"rebaseDialog"_s));
    QCOMPARE(localState(repository), before);
}

void TestPull::cancelledFetchMergesNothing()
{
    const auto [repository, colleague] = diverged();
    const QString before = localState(repository);
    const QString marker = holdFetch(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.press(quickPull);
    QTRY_VERIFY(QFile::exists(marker + u".waiting"_s));

    app.find<QPushButton>(u"transferCancel"_s)->click();

    QTRY_VERIFY(!app.shows(u"transferDialog"_s));
    QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Quick Pull"_s)->isEnabled());
    QCOMPARE(failure(app), QString());
    QCOMPARE(localState(repository), before);
}

void TestPull::closingDuringFetchMergesNothing()
{
    const auto [repository, colleague] = diverged();
    const QString before = localState(repository);
    const QString marker = holdFetch(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.press(quickPull);
    QTRY_VERIFY(QFile::exists(marker + u".waiting"_s));

    app.window()->close();
    createFile(marker);

    QTRY_VERIFY(!app.shows(u"mainWindow"_s));
    QCOMPARE(repository.id(u"origin/main"_s), colleague.id());
    QCOMPARE(localState(repository), before);
}

void TestPull::switchingBranchDuringFetchMergesNothing()
{
    const auto [repository, colleague] = diverged();
    const QString marker = holdFetch(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.press(quickPull);
    QTRY_VERIFY(QFile::exists(marker + u".waiting"_s));

    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s});
    const QString before = localState(repository);
    createFile(marker);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"Another branch was checked out"_s), qPrintable(failure(app)));
    QCOMPARE(localState(repository), before);
}

void TestPull::quickPullOnlyFastForwardsIfConfigured_data()
{
    QTest::addColumn<QStringList>("settings");
    QTest::newRow("pull.ff") << QStringList{u"pull.ff=only"_s};
    QTest::newRow("merge.ff") << QStringList{u"merge.ff=only"_s};
    // As in Git, this wins.
    QTest::newRow("pull.ff and pull.rebase") << QStringList{u"pull.ff=only"_s, u"pull.rebase=true"_s};
}

void TestPull::quickPullOnlyFastForwardsIfConfigured()
{
    QFETCH(const QStringList, settings);
    const auto [repository, colleague] = diverged();
    for (const QString &setting : settings) {
        repository.git({u"config"_s, setting.section(u'=', 0, 0), setting.section(u'=', 1)});
    }
    const QString before = localState(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY2(app.shows(u"pullDialog"_s), qPrintable(app.message() + failure(app)));
    QVERIFY2(explanation(app).contains(u"“main” and “origin/main” both have commits that the other lacks"_s), qPrintable(explanation(app)));
    QCOMPARE(localState(repository), before);
    QCOMPARE(app.find<QComboBox>(u"remote"_s)->currentText(), u"origin"_s);
    QCOMPARE(app.find<QComboBox>(u"remoteBranch"_s)->currentText(), u"main"_s);

    // What the user chooses there wins.
    choose(app, u"pullMerge"_s);
    accept(app);
    QTRY_VERIFY2(app.message().contains(u"was merged into “main”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(repository.id(u"HEAD^2"_s), colleague.id());
}

void TestPull::onlyFastForwardingStillPulls()
{
    TestRepository repository = Fixtures::linear();
    TestRepository colleague = addColleague(repository);
    follow(repository);
    push(colleague, u"From a colleague"_s);
    repository.git({u"config"_s, u"pull.ff"_s, u"only"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);
    QTRY_VERIFY2(app.message().contains(u"“main” was fast-forwarded"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(repository.id(), colleague.id());

    // With commits of its own but nothing new on the remote, there is nothing to decide either.
    repository.commit(u"My work"_s);
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.subjects().value(0), u"My work"_s);
    app.press(quickPull);
    QTRY_VERIFY2(app.message().contains(u"already contains “origin/main”"_s), qPrintable(app.message() + failure(app)));
}

void TestPull::quickPullMergesAlwaysIfConfigured_data()
{
    QTest::addColumn<QStringList>("settings");
    QTest::addColumn<bool>("mergeCommit");
    QTest::newRow("pull.ff") << QStringList{u"pull.ff=false"_s} << true;
    QTest::newRow("merge.ff") << QStringList{u"merge.ff=no"_s} << true;
    QTest::newRow("pull.ff wins") << QStringList{u"pull.ff=true"_s, u"merge.ff=false"_s} << false;
}

void TestPull::quickPullMergesAlwaysIfConfigured()
{
    QFETCH(const QStringList, settings);
    QFETCH(const bool, mergeCommit);
    const TestRepository repository = Fixtures::linear();
    TestRepository colleague = addColleague(repository);
    follow(repository);
    push(colleague, u"From a colleague"_s);
    for (const QString &setting : settings) {
        repository.git({u"config"_s, setting.section(u'=', 0, 0), setting.section(u'=', 1)});
    }
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.press(quickPull);

    QTRY_VERIFY2(app.message().contains(mergeCommit ? u"“origin/main” was merged into “main”"_s : u"“main” was fast-forwarded"_s),
                 qPrintable(app.message() + failure(app)));
    QCOMPARE(repository.id(mergeCommit ? u"HEAD^2"_s : u"HEAD"_s), colleague.id());
}

void TestPull::quickPullFromLocalUpstream_data()
{
    QTest::addColumn<bool>("hasRemote");
    QTest::newRow("no remotes") << false;
    QTest::newRow("a remote too") << true;
}

void TestPull::quickPullFromLocalUpstream()
{
    QFETCH(const bool, hasRemote);
    TestRepository repository = Fixtures::linear();
    if (hasRemote) {
        addColleague(repository);
    }
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s, u"--track"_s, u"main"_s});
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.commit(u"Main work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Quick Pull"_s)->isEnabled());

    if (hasRemote) {
        // The dialog is only about remotes, and says so.
        openDialog(app);
        QVERIFY2(explanation(app).contains(u"“topic” follows the local branch “main”"_s), qPrintable(explanation(app)));
        app.press(Qt::Key_Escape);
        QTRY_VERIFY(!app.shows(u"pullDialog"_s));
    }
    app.press(quickPull);

    QTRY_VERIFY2(app.message().contains(u"“main” was merged into “topic”"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(repository.id(u"HEAD^2"_s), repository.id(u"main"_s));
    QCOMPARE(history(repository).first(), u"Merge branch 'main' into topic"_s);
}

APP_TEST_MAIN(TestPull)
#include "test_pull.moc"
