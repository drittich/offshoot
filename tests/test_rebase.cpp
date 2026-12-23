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
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QToolButton>

using namespace Qt::StringLiterals;

class TestRebase : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void showsWhatMovesThenRebases();
    void startsFromCommitMenu();
    void previewLeavesOutWhatIsAlreadyThere();
    void previewSaysThatMergesAreFlattened();
    void movesBranchWithoutCommits();
    void alreadyOnTop();
    void cancellingChangesNothing();
    void uncommittedChangesAreExplained_data();
    void uncommittedChangesAreExplained();
    void neverStashesOnItsOwn();
    void stopsIfBranchMovedMeanwhile();
    void offeredOnlyWhereItApplies();
    void failureIsExplained();
    void continuesAfterConflict();
    void recognisesRebaseStartedOutside_data();
    void recognisesRebaseStartedOutside();
    void abortsRebaseOfDetachedHead();
    void abortNeedsConfirmation_data();
    void abortNeedsConfirmation();
    void abortStopsIfRebaseWentOn();
    void skipsCommit();
    void skipNeedsConfirmation_data();
    void skipNeedsConfirmation();
    void skipStopsIfRebaseWentOn();
    void skipThatFailsIsExplained();
    void continuesAfterStopWithoutConflict();
    void untrackedFileInTheWay();
    void tellsThatCommitBecameEmpty();
    void tellsThatLaterCommitBecameEmpty();
    void committingByHandIsNotLosing();
    void combinedCommitsAreNotLost();
};

namespace
{
/// Runs git where it is expected to stop, as the user might in a terminal.
void gitThatStops(const TestRepository &repository, const QStringList &arguments)
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"GIT_EDITOR"_s, u"true"_s);
    process.setProcessEnvironment(environment);
    process.setWorkingDirectory(repository.path());
    process.start(u"git"_s, arguments);
    QVERIFY(process.waitForFinished());
    QVERIFY2(process.exitCode() != 0, "Git was expected to stop");
}

/// "Base" and "Main work" on main; "Topic 1" and "Topic 2" on topic, which is checked out. Nothing conflicts.
TestRepository diverged()
{
    TestRepository repository;
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"Topic 1"_s);
    repository.commit(u"Topic 2"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.commit(u"Main work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    return repository;
}

/// Every ref, HEAD, and every uncommitted change.
QString state(const TestRepository &repository)
{
    return repository.git({u"for-each-ref"_s}) + u'\n' + repository.git({u"status"_s, u"--porcelain=v2"_s, u"--branch"_s});
}

/// The subjects from HEAD back to the root.
QStringList history(const TestRepository &repository)
{
    return repository.git({u"log"_s, u"--format=%s"_s}).split(u'\n');
}

QString currentBranch(const TestRepository &repository)
{
    return repository.git({u"branch"_s, u"--show-current"_s});
}

QByteArray contents(const TestRepository &repository, const QString &file)
{
    QFile opened(repository.path(file));
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : QByteArray("(no file)");
}

/// Fixtures::conflicting() with topic checked out, which has "More work" after "Topic work". Only "Topic work" conflicts.
TestRepository conflictingTopic()
{
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    repository.commit(u"More work"_s);
    return repository;
}

/// Settles the conflict of conflictingTopic().
void resolve(const TestRepository &repository, const QByteArray &content)
{
    repository.write(u"shared.txt"_s, content);
    repository.git({u"add"_s, u"shared.txt"_s});
}

/// Waits until the commits and the refs are loaded.
void waitUntilLoaded(const AppDriver &app)
{
    const auto refsShown = [&app] {
        const auto *tree = app.find<QAbstractItemView>(u"refsTree"_s);
        return tree && tree->model()->rowCount() > 0;
    };
    QTRY_VERIFY(refsShown());
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
}

bool isRebaseEnabled(const AppDriver &app)
{
    const QAction *action = app.menuItem(u"Commands"_s, u"Rebase Current Branch…"_s);
    return action && action->isEnabled();
}

/// Presses Ctrl+Shift+E on a commit.
void startRebase(const AppDriver &app, const QString &commit)
{
    app.clickCommit(commit);
    QTRY_VERIFY(isRebaseEnabled(app));
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_E);
}

/// The same, and accepts the preview.
void rebase(const AppDriver &app, const QString &commit)
{
    startRebase(app, commit);
    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));
    app.press(Qt::Key_Return);
}

/// All the texts of the preview, except for its lists.
QString preview(const AppDriver &app)
{
    const auto *dialog = app.find(u"rebaseDialog"_s);
    QStringList texts;
    for (const QLabel *label : dialog ? dialog->findChildren<QLabel *>() : QList<QLabel *>()) {
        texts << label->text();
    }
    return texts.join(u'\n');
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

QString shortId(const TestRepository &repository, const QString &revision)
{
    return repository.git({u"rev-parse"_s, u"--short"_s, revision});
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

QString notice(const AppDriver &app)
{
    const auto *widget = app.find<KMessageWidget>(u"operationNotice"_s);
    return widget ? widget->text() : QString();
}

/// One of the notice's buttons, or null.
QToolButton *noticeButton(const AppDriver &app, const QString &text)
{
    const auto *widget = app.find<KMessageWidget>(u"operationNotice"_s);
    const QList<QToolButton *> buttons = widget ? widget->findChildren<QToolButton *>() : QList<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (button->isVisible() && KLocalizedString::removeAcceleratorMarker(button->text()) == text) {
            return button;
        }
    }
    return nullptr;
}

bool isButtonEnabled(const AppDriver &app, const QString &text)
{
    const QToolButton *button = noticeButton(app, text);
    return button && button->isEnabled();
}

void pressInNotice(const AppDriver &app, const QString &button)
{
    QTRY_VERIFY2(isButtonEnabled(app, button), qPrintable(button));
    noticeButton(app, button)->click();
}

QString confirmation(const AppDriver &app)
{
    const auto *box = app.find<QMessageBox>(u"confirmation"_s);
    return box ? box->text() + u'\n' + box->informativeText() : QString();
}

void confirm(const AppDriver &app)
{
    QTRY_VERIFY(!confirmation(app).isEmpty());
    app.find<QPushButton>(u"confirmButton"_s)->click();
}
}

void TestRebase::showsWhatMovesThenRebases()
{
    const TestRepository repository = diverged();
    const QStringList moved{shortId(repository, u"topic~1"_s) + u" Topic 1"_s, shortId(repository, u"topic"_s) + u" Topic 2"_s};
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    startRebase(app, u"Main work"_s);

    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));
    QVERIFY2(preview(app).contains(u"“topic”"_s), qPrintable(preview(app)));
    QVERIFY2(preview(app).contains(shortId(repository, u"main"_s) + u" Main work"_s), qPrintable(preview(app)));
    QCOMPARE(listed(app, u"movedCommits"_s), moved);
    app.press(Qt::Key_Return);

    QTRY_VERIFY2(app.message().contains(u"“topic” was rebased onto “main”"_s), qPrintable(app.message()));
    QCOMPARE(history(repository), QStringList({u"Topic 2"_s, u"Topic 1"_s, u"Main work"_s, u"Base"_s}));
    QCOMPARE(currentBranch(repository), u"topic"_s);
}

void TestRebase::startsFromCommitMenu()
{
    const TestRepository repository = diverged();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.openCommitMenu(u"Main work"_s);
    app.choose(u"commitMenu"_s, u"Rebase Current Branch onto This…"_s);
    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));
    app.press(Qt::Key_Return);

    QTRY_COMPARE(history(repository).value(2), u"Main work"_s);
}

void TestRebase::previewLeavesOutWhatIsAlreadyThere()
{
    const TestRepository repository = diverged();
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"cherry-pick"_s, u"topic~1"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    const QString there = shortId(repository, u"topic~1"_s) + u" Topic 1"_s;
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    startRebase(app, u"Main work"_s);
    QTRY_COMPARE(listed(app, u"movedCommits"_s).size(), 2);
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(u"rebaseDialog"_s));

    // The newest commit with this subject is the copy on main.
    app.clickRef(u"main"_s);
    QTRY_VERIFY(app.selectedSubjects() == QStringList{u"Topic 1"_s});
    app.window()->activateWindow();
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_E);
    QTRY_COMPARE(listed(app, u"alreadyThere"_s), QStringList{there});
    QCOMPARE(listed(app, u"movedCommits"_s), QStringList{shortId(repository, u"topic"_s) + u" Topic 2"_s});
    app.press(Qt::Key_Return);

    QTRY_COMPARE(history(repository), QStringList({u"Topic 2"_s, u"Topic 1"_s, u"Main work"_s, u"Base"_s}));
    // What the preview announced isn't news.
    QTRY_VERIFY(app.message().contains(u"was rebased"_s));
    QVERIFY2(!app.message().contains(u"Topic 1"_s), qPrintable(app.message()));
}

void TestRebase::previewSaysThatMergesAreFlattened()
{
    TestRepository repository = diverged();
    // What the preview says must hold, whatever is configured.
    repository.git({u"config"_s, u"rebase.rebaseMerges"_s, u"true"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"side"_s, u"topic~1"_s});
    repository.commit(u"Side work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    repository.git({u"merge"_s, u"--quiet"_s, u"--no-edit"_s, u"side"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    startRebase(app, u"Main work"_s);

    QTRY_COMPARE(listed(app, u"movedCommits"_s).size(), 3);
    QVERIFY2(preview(app).contains(u"1 merge commit"_s), qPrintable(preview(app)));
    app.press(Qt::Key_Return);
    QTRY_VERIFY(app.message().contains(u"was rebased"_s));
    QCOMPARE(history(repository).size(), 5);
    QCOMPARE(repository.git({u"rev-list"_s, u"--merges"_s, u"--count"_s, u"HEAD"_s}), u"0"_s);
}

void TestRebase::movesBranchWithoutCommits()
{
    const TestRepository repository = diverged();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"behind"_s, u"main~1"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    startRebase(app, u"Main work"_s);
    QTRY_VERIFY2(preview(app).contains(u"no commits to move"_s), qPrintable(preview(app)));
    app.press(Qt::Key_Return);

    QTRY_COMPARE(repository.id(u"behind"_s), repository.id(u"main"_s));
    QCOMPARE(currentBranch(repository), u"behind"_s);
}

void TestRebase::alreadyOnTop()
{
    const TestRepository repository = diverged();
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    startRebase(app, u"Base"_s);

    QTRY_VERIFY2(app.message().contains(u"nothing to rebase"_s), qPrintable(app.message()));
    QVERIFY(!app.shows(u"rebaseDialog"_s));
    QCOMPARE(state(repository), before);
}

void TestRebase::cancellingChangesNothing()
{
    const TestRepository repository = diverged();
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    startRebase(app, u"Main work"_s);
    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));
    app.press(Qt::Key_Escape);

    QTRY_VERIFY(!app.shows(u"rebaseDialog"_s));
    QTRY_VERIFY(isRebaseEnabled(app));
    QCOMPARE(state(repository), before);
}

void TestRebase::uncommittedChangesAreExplained_data()
{
    QTest::addColumn<bool>("isStaged");
    QTest::newRow("staged") << true;
    QTest::newRow("unstaged") << false;
}

void TestRebase::uncommittedChangesAreExplained()
{
    QFETCH(const bool, isStaged);
    const TestRepository repository = diverged();
    // Git would stash on its own.
    repository.git({u"config"_s, u"rebase.autoStash"_s, u"true"_s});
    repository.write(u"Base.txt"_s, "uncommitted\n");
    if (isStaged) {
        repository.git({u"add"_s, u"Base.txt"_s});
    }
    repository.write(u"untracked.txt"_s, "harmless\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    startRebase(app, u"Main work"_s);

    QTRY_COMPARE(listed(app, u"uncommittedFiles"_s), QStringList{u"Base.txt"_s});
    QVERIFY2(preview(app).contains(u"Commit or stash"_s), qPrintable(preview(app)));
    QVERIFY(!app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
    app.press(Qt::Key_Return);
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(u"rebaseDialog"_s));
    QCOMPARE(state(repository), before);
}

void TestRebase::neverStashesOnItsOwn()
{
    const TestRepository repository = diverged();
    repository.git({u"config"_s, u"rebase.autoStash"_s, u"true"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    startRebase(app, u"Main work"_s);
    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));

    // Changed while the preview was open.
    repository.write(u"Base.txt"_s, "uncommitted\n");
    const QString before = state(repository);
    app.press(Qt::Key_Return);

    QTRY_VERIFY2(failure(app).contains(u"unstaged changes"_s), qPrintable(failure(app)));
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"Base.txt"_s), "uncommitted\n");
}

void TestRebase::stopsIfBranchMovedMeanwhile()
{
    TestRepository repository = diverged();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    startRebase(app, u"Main work"_s);
    QTRY_VERIFY(app.shows(u"rebaseDialog"_s));

    repository.commit(u"Topic 3"_s);
    const QString before = state(repository);
    app.press(Qt::Key_Return);

    QTRY_VERIFY2(failure(app).contains(u"changed"_s), qPrintable(failure(app)));
    QCOMPARE(state(repository), before);
}

void TestRebase::offeredOnlyWhereItApplies()
{
    const TestRepository repository = diverged();
    repository.write(u"untracked.txt"_s, "new\n");
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    // Onto itself.
    app.clickCommit(u"Topic 2"_s);
    QVERIFY(!isRebaseEnabled(app));
    app.clickCommit(u"Main work"_s);
    QTRY_VERIFY(isRebaseEnabled(app));
    app.clickCommit(u"Working directory"_s);
    QVERIFY(!isRebaseEnabled(app));

    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
    app.press(Qt::Key_F5);
    app.clickCommit(u"Main work"_s);
    QTRY_VERIFY(!isRebaseEnabled(app));
}

void TestRebase::failureIsExplained()
{
    const TestRepository repository = diverged();
    repository.setHook(u"pre-rebase"_s, "echo not allowed here\nexit 1\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    rebase(app, u"Main work"_s);

    QTRY_VERIFY2(failure(app).contains(u"“topic” could not be rebased onto “main”"_s), qPrintable(failure(app)));
    QVERIFY(failure(app).contains(u"not allowed here"_s));
    QCOMPARE(state(repository), before);
}

void TestRebase::continuesAfterConflict()
{
    const TestRepository repository = conflictingTopic();
    repository.git({u"config"_s, u"core.editor"_s, u"touch '%1'; true"_s.arg(repository.path(u".git/editor-opened"_s))});
    const QString applied = shortId(repository, u"topic~1"_s);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    rebase(app, u"Main work"_s);

    QTRY_VERIFY2(notice(app).contains(u"“topic” onto “main”"_s), qPrintable(notice(app)));
    QVERIFY2(notice(app).contains(u"step 1 of 2"_s), qPrintable(notice(app)));
    QVERIFY2(notice(app).contains(applied + u" “Topic work”"_s), qPrintable(notice(app)));
    QCOMPARE(failure(app), QString());
    QVERIFY(noticeButton(app, u"Continue"_s));
    QVERIFY(!isButtonEnabled(app, u"Continue"_s));
    QTRY_VERIFY(isButtonEnabled(app, u"Skip…"_s));
    QVERIFY(isButtonEnabled(app, u"Abort…"_s));
    app.clickCommit(u"Base"_s);
    QVERIFY(!isRebaseEnabled(app));

    // The first side is Git's "ours", which isn't the user's own.
    pressInNotice(app, u"Resolve Conflicts…"_s);
    QTRY_VERIFY(app.shows(u"conflictSides"_s));
    const QStringList sides = app.find<QLabel>(u"conflictSides"_s)->text().split(u'\n');
    QVERIFY2(sides.value(0).startsWith(u"“main”: what you are rebasing “topic” onto"_s), qPrintable(sides.value(0)));
    QVERIFY2(sides.value(1).contains(u"“Topic work”: your commit from “topic”"_s), qPrintable(sides.value(1)));

    resolve(repository, "both\n");
    app.press(Qt::Key_F5);
    pressInNotice(app, u"Continue"_s);

    QTRY_COMPARE(notice(app), QString());
    QTRY_VERIFY2(app.message().contains(u"“topic” was rebased onto “main”"_s), qPrintable(app.message()));
    QCOMPARE(history(repository), QStringList({u"More work"_s, u"Topic work"_s, u"Main work"_s, u"Base"_s}));
    QCOMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(contents(repository, u"shared.txt"_s), "both\n");
    QVERIFY(!QFile::exists(repository.path(u".git/editor-opened"_s)));
    // Nothing is missing, so there is nothing to say about it.
    QVERIFY2(!app.message().contains(u"Topic work"_s), qPrintable(app.message()));
}

void TestRebase::recognisesRebaseStartedOutside_data()
{
    QTest::addColumn<QString>("backend");
    QTest::newRow("default") << u"--merge"_s;
    QTest::newRow("apply") << u"--apply"_s;
}

void TestRebase::recognisesRebaseStartedOutside()
{
    QFETCH(const QString, backend);
    const TestRepository repository = conflictingTopic();
    const QString before = state(repository);
    gitThatStops(repository, {u"rebase"_s, backend, u"main"_s});
    AppDriver app({repository.path()});

    QTRY_VERIFY2(notice(app).contains(u"“topic” onto “main”"_s), qPrintable(notice(app)));
    QVERIFY2(notice(app).contains(u"step 1 of 2"_s), qPrintable(notice(app)));
    QTRY_VERIFY(isButtonEnabled(app, u"Skip…"_s));
    resolve(repository, "both\n");
    app.press(Qt::Key_F5);
    QTRY_VERIFY(isButtonEnabled(app, u"Continue"_s));
    pressInNotice(app, u"Abort…"_s);
    confirm(app);

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(failure(app), QString());
    QCOMPARE(state(repository), before);
    QCOMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(contents(repository, u"shared.txt"_s), "topic\n");
}

void TestRebase::abortsRebaseOfDetachedHead()
{
    const TestRepository repository = conflictingTopic();
    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
    const QString before = state(repository);
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    AppDriver app({repository.path()});

    QTRY_VERIFY2(notice(app).contains(u"rebase onto “main”"_s), qPrintable(notice(app)));
    pressInNotice(app, u"Abort…"_s);
    confirm(app);

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(state(repository), before);
}

void TestRebase::abortNeedsConfirmation_data()
{
    QTest::addColumn<int>("key");
    QTest::newRow("Enter") << int(Qt::Key_Return);
    QTest::newRow("Escape") << int(Qt::Key_Escape);
}

void TestRebase::abortNeedsConfirmation()
{
    QFETCH(const int, key);
    const TestRepository repository = conflictingTopic();
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    resolve(repository, "both\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});

    pressInNotice(app, u"Abort…"_s);
    QTRY_VERIFY2(confirmation(app).contains(u"Abort the rebase?"_s), qPrintable(confirmation(app)));
    QVERIFY2(confirmation(app).contains(u"“topic” goes back"_s), qPrintable(confirmation(app)));
    QVERIFY2(confirmation(app).contains(u"• shared.txt"_s), qPrintable(confirmation(app)));
    app.press(Qt::Key(key));

    QTRY_COMPARE(confirmation(app), QString());
    QTRY_VERIFY(isButtonEnabled(app, u"Continue"_s));
    QCOMPARE(state(repository), before);
}

void TestRebase::abortStopsIfRebaseWentOn()
{
    TestRepository repository = conflictingTopic();
    repository.write(u"shared.txt"_s, "last\n");
    repository.commit(u"Last work"_s);
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    AppDriver app({repository.path()});
    pressInNotice(app, u"Abort…"_s);
    QTRY_VERIFY(!confirmation(app).isEmpty());

    resolve(repository, "both\n");
    gitThatStops(repository, {u"rebase"_s, u"--continue"_s});
    const QString before = state(repository);
    app.find<QPushButton>(u"confirmButton"_s)->click();

    QTRY_VERIFY2(failure(app).contains(u"changed"_s), qPrintable(failure(app)));
    QCOMPARE(state(repository), before);
}

void TestRebase::skipsCommit()
{
    const TestRepository repository = conflictingTopic();
    const QString skipped = shortId(repository, u"topic~1"_s) + u" Topic work"_s;
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    rebase(app, u"Main work"_s);

    pressInNotice(app, u"Skip…"_s);
    QTRY_VERIFY2(confirmation(app).contains(u"“Topic work”"_s), qPrintable(confirmation(app)));
    confirm(app);

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(history(repository), QStringList({u"More work"_s, u"Main work"_s, u"Base"_s}));
    QCOMPARE(currentBranch(repository), u"topic"_s);
    QCOMPARE(contents(repository, u"shared.txt"_s), "main\n");
    QTRY_VERIFY2(app.message().contains(skipped), qPrintable(app.message()));
}

void TestRebase::skipNeedsConfirmation_data()
{
    abortNeedsConfirmation_data();
}

void TestRebase::skipNeedsConfirmation()
{
    QFETCH(const int, key);
    const TestRepository repository = conflictingTopic();
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    const QString before = state(repository);
    AppDriver app({repository.path()});

    pressInNotice(app, u"Skip…"_s);
    QTRY_VERIFY(!confirmation(app).isEmpty());
    app.press(Qt::Key(key));

    QTRY_COMPARE(confirmation(app), QString());
    QTRY_VERIFY(isButtonEnabled(app, u"Skip…"_s));
    QCOMPARE(state(repository), before);
}

void TestRebase::skipStopsIfRebaseWentOn()
{
    TestRepository repository = conflictingTopic();
    repository.write(u"shared.txt"_s, "last\n");
    repository.commit(u"Last work"_s);
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    AppDriver app({repository.path()});
    pressInNotice(app, u"Skip…"_s);
    QTRY_VERIFY(!confirmation(app).isEmpty());

    resolve(repository, "both\n");
    gitThatStops(repository, {u"rebase"_s, u"--continue"_s});
    const QString before = state(repository);
    app.find<QPushButton>(u"confirmButton"_s)->click();

    QTRY_VERIFY2(failure(app).contains(u"changed"_s), qPrintable(failure(app)));
    QCOMPARE(state(repository), before);
}

void TestRebase::skipThatFailsIsExplained()
{
    const TestRepository repository = conflictingTopic();
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(isButtonEnabled(app, u"Skip…"_s));
    repository.write(u".git/index.lock"_s, "");

    // The files are still in conflict, but that isn't what stopped it.
    pressInNotice(app, u"Skip…"_s);
    confirm(app);

    QTRY_VERIFY2(failure(app).contains(u"index.lock"_s), qPrintable(failure(app)));
}

void TestRebase::continuesAfterStopWithoutConflict()
{
    const TestRepository repository = diverged();
    repository.git({u"-c"_s, u"sequence.editor=sed -i 's/^pick/edit/'"_s, u"rebase"_s, u"--quiet"_s, u"--interactive"_s, u"main"_s});
    AppDriver app({repository.path()});

    QTRY_VERIFY2(notice(app).contains(u"step 1 of 2"_s), qPrintable(notice(app)));
    // The commit is in the branch already, so skipping wouldn't leave it out.
    QVERIFY(!noticeButton(app, u"Skip…"_s));
    pressInNotice(app, u"Continue"_s);
    QTRY_VERIFY2(notice(app).contains(u"step 2 of 2"_s), qPrintable(notice(app)));
    QCOMPARE(failure(app), QString());
    pressInNotice(app, u"Continue"_s);

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(history(repository), QStringList({u"Topic 2"_s, u"Topic 1"_s, u"Main work"_s, u"Base"_s}));
}

void TestRebase::untrackedFileInTheWay()
{
    const TestRepository repository = diverged();
    // Topic 2 adds a file that is ignored and present once the branch no longer has it.
    repository.setHook(u"post-checkout"_s, "echo precious > 'Topic 2.txt'\n");
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    rebase(app, u"Main work"_s);

    QTRY_VERIFY2(failure(app).contains(u"untracked"_s), qPrintable(failure(app)));
    app.press(Qt::Key_Escape);
    QCOMPARE(contents(repository, u"Topic 2.txt"_s), "precious\n");
    QTRY_VERIFY(isButtonEnabled(app, u"Continue"_s));
    // Git would try the same commit again.
    QVERIFY(!noticeButton(app, u"Skip…"_s));

    QVERIFY(QFile::remove(repository.path(u"Topic 2.txt"_s)));
    repository.setHook(u"post-checkout"_s, "exit 0\n");
    pressInNotice(app, u"Continue"_s);
    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(history(repository), QStringList({u"Topic 2"_s, u"Topic 1"_s, u"Main work"_s, u"Base"_s}));
}

void TestRebase::tellsThatCommitBecameEmpty()
{
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"small"_s, u"main~1"_s});
    repository.write(u"shared.txt"_s, "small\n");
    repository.git({u"commit"_s, u"--quiet"_s, u"--all"_s, u"--message"_s, u"Small work"_s});
    repository.commit(u"More work"_s);
    const QString dropped = shortId(repository, u"small~1"_s) + u" Small work"_s;
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    rebase(app, u"Main work"_s);
    QTRY_VERIFY(!notice(app).isEmpty());

    // Main's version leaves nothing of the commit.
    resolve(repository, "main\n");
    app.press(Qt::Key_F5);
    pressInNotice(app, u"Continue"_s);

    QTRY_VERIFY2(app.message().contains(dropped), qPrintable(app.message()));
    QVERIFY2(!app.message().contains(u"More work"_s), qPrintable(app.message()));
    QCOMPARE(history(repository), QStringList({u"More work"_s, u"Main work"_s, u"Base"_s}));
}

void TestRebase::tellsThatLaterCommitBecameEmpty()
{
    TestRepository repository;
    repository.write(u"shared.txt"_s, "base\n");
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.write(u"shared.txt"_s, "base\nnew\n");
    repository.git({u"commit"_s, u"--quiet"_s, u"--all"_s, u"--message"_s, u"Add line"_s});
    repository.commit(u"More work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    // The same change and another one, so it isn't recognised as the same commit beforehand.
    repository.write(u"shared.txt"_s, "base\nnew\n");
    repository.commit(u"Main work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    const QString dropped = shortId(repository, u"topic~1"_s) + u" Add line"_s;
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    rebase(app, u"Main work"_s);

    QTRY_VERIFY2(app.message().contains(dropped), qPrintable(app.message()));
    QCOMPARE(history(repository), QStringList({u"More work"_s, u"Main work"_s, u"Base"_s}));
}

void TestRebase::committingByHandIsNotLosing()
{
    const TestRepository repository = conflictingTopic();
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    resolve(repository, "both\n");
    repository.git({u"commit"_s, u"--quiet"_s, u"--message"_s, u"Topic work"_s});
    AppDriver app({repository.path()});

    pressInNotice(app, u"Continue"_s);

    QTRY_VERIFY(app.message().contains(u"was rebased"_s));
    QVERIFY2(!app.message().contains(u"Topic work"_s), qPrintable(app.message()));
    QCOMPARE(history(repository), QStringList({u"More work"_s, u"Topic work"_s, u"Main work"_s, u"Base"_s}));
}

void TestRebase::combinedCommitsAreNotLost()
{
    const TestRepository repository = conflictingTopic();
    gitThatStops(repository, {u"-c"_s, u"sequence.editor=sed -i '2s/^pick/fixup/'"_s, u"rebase"_s, u"--interactive"_s, u"main"_s});
    resolve(repository, "both\n");
    AppDriver app({repository.path()});

    pressInNotice(app, u"Continue"_s);

    QTRY_VERIFY(app.message().contains(u"was rebased"_s));
    QCOMPARE(history(repository), QStringList({u"Topic work"_s, u"Main work"_s, u"Base"_s}));
    QVERIFY2(!app.message().contains(u"More work"_s), qPrintable(app.message()));
}

APP_TEST_MAIN(TestRebase)
#include "test_rebase.moc"
