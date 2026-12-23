#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QAbstractItemView>
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QToolButton>

using namespace Qt::StringLiterals;

class TestCherryPick : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void cherryPicks();
    void reverts();
    void refusesIfHeadHasMoved_data();
    void refusesIfHeadHasMoved();
    void offeredOnlyWhereItApplies();
    void conflictIsContinued_data();
    void conflictIsContinued();
    void conflictIsLeft_data();
    void conflictIsLeft();
    void leavingNeedsConfirmation_data();
    void leavingNeedsConfirmation();
    void leavingStopsIfReplaced_data();
    void leavingStopsIfReplaced();
    void abortsSeries();
    void skipsOneOfSeries();
    void finishesSeriesBetweenCommits_data();
    void finishesSeriesBetweenCommits();
    void resultWithoutChanges_data();
    void resultWithoutChanges();
    void resolvedWithoutChanges_data();
    void resolvedWithoutChanges();
    void leavesOutEmptyCommitsOfSeries();
    void refusedRevertKeepsStagedChanges();
    void failedRevertLeavesNothing();
    void failedCherryPickCanBeContinued();
    void mergeNeedsMainline_data();
    void mergeNeedsMainline();
    void mainlineCanBeCancelled();
};

namespace
{
const QString cherryPickEntry = u"Cherry-Pick"_s;
const QString revertEntry = u"Revert"_s;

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

QByteArray contents(const TestRepository &repository, const QString &file)
{
    QFile opened(repository.path(file));
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : QByteArray("(no file)");
}

/// Every ref, HEAD, and every uncommitted change.
QString state(const TestRepository &repository)
{
    return repository.git({u"for-each-ref"_s}) + u'\n' + repository.git({u"status"_s, u"--porcelain=v2"_s, u"--branch"_s});
}

/// The subjects of the commits on the current branch, newest first.
QStringList branchSubjects(const TestRepository &repository)
{
    return repository.git({u"log"_s, u"--first-parent"_s, u"--format=%s"_s}).split(u'\n');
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

void press(const AppDriver &app, const QString &button)
{
    QTRY_VERIFY2(isButtonEnabled(app, button), qPrintable(button));
    noticeButton(app, button)->click();
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

/// Waits until the commits and refs are loaded.
void waitUntilLoaded(const AppDriver &app)
{
    const auto refsShown = [&app] {
        const auto *tree = app.find<QAbstractItemView>(u"refsTree"_s);
        return tree && tree->model()->rowCount() > 0;
    };
    QTRY_VERIFY(refsShown());
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
}

/// Right-clicks a commit and chooses an entry.
void choose(const AppDriver &app, const QString &commit, const QString &entry)
{
    app.openCommitMenu(commit);
    QTRY_VERIFY(app.enabledEntries(u"commitMenu"_s).contains(entry));
    app.choose(u"commitMenu"_s, entry);
}

void closeMenu(const AppDriver &app)
{
    app.find<QMenu>(u"commitMenu"_s)->close();
}

void confirm(const AppDriver &app)
{
    QTRY_VERIFY(!app.confirmation().isEmpty());
    app.find<QPushButton>(u"confirmButton"_s)->click();
}

/// Resolves the conflict in shared.txt on the command line.
void resolve(const AppDriver &app, const TestRepository &repository, const QByteArray &content)
{
    repository.write(u"shared.txt"_s, content);
    repository.git({u"add"_s, u"shared.txt"_s});
    app.menuItem(u"Repository"_s, u"Refresh"_s)->trigger();
    QTRY_VERIFY(!notice(app).contains(u"in conflict"_s));
}

/// The rows for something that both actions do with "Topic work", which conflicts with main.
void addBothActions()
{
    QTest::addColumn<QString>("entry");
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("newSubject");
    QTest::newRow("cherry-pick") << cherryPickEntry << u"cherry-pick"_s << u"Topic work"_s;
    QTest::newRow("revert") << revertEntry << u"revert"_s << u"Revert \"Topic work\""_s;
}
}

void TestCherryPick::cherryPicks()
{
    TestRepository repository = Fixtures::merged();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s, u"main~1"_s});
    repository.write(u"Base.txt"_s, "uncommitted\n");
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    choose(app, u"Feature work"_s, cherryPickEntry);

    QTRY_COMPARE(branchSubjects(repository), QStringList({u"Feature work"_s, u"Main work"_s, u"Base"_s}));
    QTRY_VERIFY2(app.message().contains(u"“Feature work” was cherry-picked"_s), qPrintable(app.message()));
    QTRY_COMPARE(app.subjects().count(u"Feature work"_s), 2);
    QCOMPARE(contents(repository, u"Base.txt"_s), "uncommitted\n");
    QCOMPARE(notice(app), QString());
}

void TestCherryPick::reverts()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    choose(app, u"Commit 2"_s, revertEntry);

    QTRY_COMPARE(branchSubjects(repository).first(), u"Revert \"Commit 2\""_s);
    QTRY_VERIFY2(app.message().contains(u"“Commit 2” was reverted"_s), qPrintable(app.message()));
    QCOMPARE(contents(repository, u"Commit 2.txt"_s), "(no file)");
    QVERIFY(QFile::exists(repository.path(u"Commit 3.txt"_s)));
    QCOMPARE(notice(app), QString());
}

void TestCherryPick::offeredOnlyWhereItApplies()
{
    const TestRepository repository = Fixtures::conflicting();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    for (const QString &row : {u"Working directory"_s, u"Commit index"_s}) {
        app.openCommitMenu(row);
        QTRY_VERIFY2(app.disabledEntries(u"commitMenu"_s).contains(cherryPickEntry), qPrintable(row));
        QVERIFY2(app.disabledEntries(u"commitMenu"_s).contains(revertEntry), qPrintable(row));
        closeMenu(app);
    }

    // The current commit is there already, but can be undone.
    app.openCommitMenu(u"Main work"_s);
    QTRY_VERIFY(app.enabledEntries(u"commitMenu"_s).contains(revertEntry));
    QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(cherryPickEntry));
    closeMenu(app);

    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(!notice(app).isEmpty());
    app.openCommitMenu(u"Topic work"_s);
    QTRY_VERIFY(app.disabledEntries(u"commitMenu"_s).contains(cherryPickEntry));
    QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(revertEntry));
}

void TestCherryPick::conflictIsContinued_data()
{
    addBothActions();
}

void TestCherryPick::conflictIsContinued()
{
    QFETCH(const QString, entry);
    QFETCH(const QString, name);
    QFETCH(const QString, newSubject);
    const TestRepository repository = Fixtures::conflicting();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    choose(app, u"Topic work"_s, entry);

    QTRY_VERIFY2(notice(app).contains(u"The %1 of “Topic work” is unfinished"_s.arg(name)), qPrintable(notice(app)));
    QVERIFY2(notice(app).contains(u"1 file"_s), qPrintable(notice(app)));
    QCOMPARE(failure(app), QString());
    QCOMPARE(app.message(), QString());
    QVERIFY(!isButtonEnabled(app, u"Continue"_s));
    QTRY_VERIFY(isButtonEnabled(app, u"Skip…"_s));
    QVERIFY(isButtonEnabled(app, u"Abort…"_s));
    QVERIFY(isButtonEnabled(app, u"Resolve Conflicts…"_s));

    resolve(app, repository, "both\n");
    press(app, u"Continue"_s);

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(branchSubjects(repository), QStringList({newSubject, u"Main work"_s, u"Base"_s}));
    QCOMPARE(repository.git({u"show"_s, u"HEAD:shared.txt"_s}), u"both"_s);
    QCOMPARE(failure(app), QString());
}

void TestCherryPick::conflictIsLeft_data()
{
    QTest::addColumn<QString>("entry");
    QTest::addColumn<QString>("button");
    QTest::newRow("skip cherry-pick") << cherryPickEntry << u"Skip…"_s;
    QTest::newRow("skip revert") << revertEntry << u"Skip…"_s;
    QTest::newRow("abort cherry-pick") << cherryPickEntry << u"Abort…"_s;
    QTest::newRow("abort revert") << revertEntry << u"Abort…"_s;
}

void TestCherryPick::conflictIsLeft()
{
    QFETCH(const QString, entry);
    QFETCH(const QString, button);
    const TestRepository repository = Fixtures::conflicting();
    // Work that neither action touches.
    repository.write(u"Base.txt"_s, "uncommitted\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    choose(app, u"Topic work"_s, entry);

    press(app, button);
    confirm(app);

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"shared.txt"_s), "main\n");
    QCOMPARE(contents(repository, u"Base.txt"_s), "uncommitted\n");
    QCOMPARE(failure(app), QString());
}

void TestCherryPick::leavingNeedsConfirmation_data()
{
    QTest::addColumn<QString>("button");
    QTest::addColumn<int>("key");
    for (const char *button : {"Skip…", "Abort…"}) {
        QTest::addRow("%s, Enter", button) << QString::fromUtf8(button) << int(Qt::Key_Return);
        QTest::addRow("%s, Escape", button) << QString::fromUtf8(button) << int(Qt::Key_Escape);
    }
}

void TestCherryPick::leavingNeedsConfirmation()
{
    QFETCH(const QString, button);
    QFETCH(const int, key);
    const TestRepository repository = Fixtures::conflicting();
    gitThatStops(repository, {u"cherry-pick"_s, u"topic"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    resolve(app, repository, "both\n");
    const QString before = state(repository);

    press(app, button);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    QVERIFY2(app.confirmation().contains(u"cherry-pick"_s), qPrintable(app.confirmation()));
    QVERIFY2(app.confirmation().contains(u"• shared.txt"_s), qPrintable(app.confirmation()));
    app.press(Qt::Key(key));

    QTRY_COMPARE(app.confirmation(), QString());
    QTRY_VERIFY(isButtonEnabled(app, u"Continue"_s));
    QCOMPARE(state(repository), before);
}

void TestCherryPick::leavingStopsIfReplaced_data()
{
    QTest::addColumn<QString>("button");
    QTest::newRow("skip") << u"Skip…"_s;
    QTest::newRow("abort") << u"Abort…"_s;
}

void TestCherryPick::leavingStopsIfReplaced()
{
    QFETCH(const QString, button);
    const TestRepository repository = Fixtures::conflicting();
    gitThatStops(repository, {u"cherry-pick"_s, u"topic"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    press(app, button);
    QTRY_VERIFY(!app.confirmation().isEmpty());

    repository.git({u"cherry-pick"_s, u"--abort"_s});
    gitThatStops(repository, {u"revert"_s, u"topic"_s});
    app.find<QPushButton>(u"confirmButton"_s)->click();

    QTRY_VERIFY2(failure(app).contains(u"changed"_s), qPrintable(failure(app)));
    QCOMPARE(repository.id(u"REVERT_HEAD"_s), repository.id(u"topic"_s));
}

namespace
{
/// Branch topic has "First", "Conflict" and "Last". Picking all three into main stops at the second.
TestRepository series()
{
    TestRepository repository;
    repository.write(u"shared.txt"_s, "base\n");
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"First"_s);
    repository.write(u"shared.txt"_s, "topic\n");
    repository.commit(u"Conflict"_s);
    repository.commit(u"Last"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"shared.txt"_s, "main\n");
    repository.commit(u"Main work"_s);
    gitThatStops(repository, {u"cherry-pick"_s, u"main..topic"_s});
    return repository;
}
}

void TestCherryPick::abortsSeries()
{
    const TestRepository repository = series();
    AppDriver app({repository.path()});
    press(app, u"Abort…"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    // Unlike for a single commit, there is one that would be lost.
    QVERIFY2(app.confirmation().contains(u"commits already created from this series will be removed"_s), qPrintable(app.confirmation()));
    confirm(app);

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(branchSubjects(repository), QStringList({u"Main work"_s, u"Base"_s}));
}

void TestCherryPick::skipsOneOfSeries()
{
    const TestRepository repository = series();
    AppDriver app({repository.path()});
    press(app, u"Skip…"_s);
    confirm(app);

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(branchSubjects(repository), QStringList({u"Last"_s, u"First"_s, u"Main work"_s, u"Base"_s}));
}

void TestCherryPick::finishesSeriesBetweenCommits_data()
{
    QTest::addColumn<QString>("button");
    QTest::addColumn<QStringList>("subjects");
    QTest::newRow("continue") << u"Continue"_s << QStringList{u"Last"_s, u"By hand"_s, u"First"_s, u"Main work"_s, u"Base"_s};
    QTest::newRow("abort") << u"Abort…"_s << QStringList{u"By hand"_s, u"First"_s, u"Main work"_s, u"Base"_s};
}

void TestCherryPick::finishesSeriesBetweenCommits()
{
    QFETCH(const QString, button);
    QFETCH(const QStringList, subjects);
    TestRepository repository = series();
    repository.commit(u"By hand"_s);
    AppDriver app({repository.path()});
    QTRY_VERIFY2(notice(app).contains(u"cherry-pick"_s), qPrintable(notice(app)));
    // Git has nothing to skip here.
    QVERIFY(!noticeButton(app, u"Skip…"_s));

    press(app, button);
    if (button == u"Abort…"_s) {
        QTRY_VERIFY(!app.confirmation().isEmpty());
        QVERIFY2(app.confirmation().contains(u"stay"_s), qPrintable(app.confirmation()));
        confirm(app);
    }

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(branchSubjects(repository), subjects);
    QCOMPARE(failure(app), QString());
}

void TestCherryPick::resultWithoutChanges_data()
{
    QTest::addColumn<QString>("entry");
    QTest::addColumn<QString>("commit");
    QTest::newRow("cherry-pick, there already") << cherryPickEntry << u"Same change"_s;
    QTest::newRow("cherry-pick, empty itself") << cherryPickEntry << u"Empty"_s;
    QTest::newRow("revert, undone already") << revertEntry << u"Undone"_s;
    QTest::newRow("revert, empty itself") << revertEntry << u"Empty"_s;
}

void TestCherryPick::resultWithoutChanges()
{
    QFETCH(const QString, entry);
    QFETCH(const QString, commit);
    TestRepository repository;
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.write(u"same.txt"_s, "same\n");
    repository.git({u"add"_s, u"--all"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"Same change"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Empty"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"same.txt"_s, "same\n");
    repository.commit(u"Own version"_s);
    repository.commit(u"Undone"_s);
    repository.git({u"revert"_s, u"--no-edit"_s, u"HEAD"_s});
    repository.write(u"Base.txt"_s, "uncommitted\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    choose(app, commit, entry);

    QTRY_VERIFY2(app.message().contains(u"no commit was created"_s), qPrintable(app.message()));
    QVERIFY2(app.message().contains(u"“"_s + commit + u"”"_s), qPrintable(app.message()));
    QCOMPARE(failure(app), QString());
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"Base.txt"_s), "uncommitted\n");
    QCOMPARE(notice(app), QString());

    // Git's prepared message isn't left over for the next commit.
    app.menuItem(u"Commands"_s, u"Commit…"_s)->trigger();
    QTRY_VERIFY(app.find<QPlainTextEdit>(u"commitMessage"_s));
    QTRY_VERIFY(app.find<QPlainTextEdit>(u"commitMessage"_s)->isEnabled());
    QCOMPARE(app.find<QPlainTextEdit>(u"commitMessage"_s)->toPlainText(), QString());
    QVERIFY(!QFile::exists(repository.path(u".git/MERGE_MSG"_s)));
}

void TestCherryPick::resolvedWithoutChanges_data()
{
    addBothActions();
}

void TestCherryPick::resolvedWithoutChanges()
{
    QFETCH(const QString, entry);
    const TestRepository repository = Fixtures::conflicting();
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    choose(app, u"Topic work"_s, entry);
    QTRY_VERIFY(!notice(app).isEmpty());
    if (entry == cherryPickEntry) {
        // The commit also added a file of its own.
        repository.git({u"rm"_s, u"--quiet"_s, u"--force"_s, u"Topic work.txt"_s});
    }

    resolve(app, repository, "main\n");
    press(app, u"Continue"_s);

    QTRY_COMPARE(notice(app), QString());
    QTRY_VERIFY2(app.message().contains(u"no commit was created"_s), qPrintable(app.message()));
    QCOMPARE(failure(app), QString());
    QCOMPARE(state(repository), before);
}

void TestCherryPick::leavesOutEmptyCommitsOfSeries()
{
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Empty"_s});
    repository.commit(u"Last"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    gitThatStops(repository, {u"cherry-pick"_s, u"main..topic"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    resolve(app, repository, "both\n");
    press(app, u"Continue"_s);

    QTRY_COMPARE(notice(app), QString());
    QTRY_VERIFY2(app.message().contains(u"One commit was left out"_s), qPrintable(app.message()));
    QCOMPARE(branchSubjects(repository), QStringList({u"Last"_s, u"Topic work"_s, u"Main work"_s, u"Base"_s}));
}

void TestCherryPick::refusedRevertKeepsStagedChanges()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"Commit 1.txt"_s, "staged\n");
    repository.git({u"add"_s, u"Commit 1.txt"_s});
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    choose(app, u"Commit 2"_s, revertEntry);

    QTRY_VERIFY2(failure(app).contains(u"“Commit 2” could not be reverted"_s), qPrintable(failure(app)));
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"Commit 1.txt"_s), "staged\n");
}

void TestCherryPick::failedRevertLeavesNothing()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"Commit 1.txt"_s, "uncommitted\n");
    repository.setHook(u"prepare-commit-msg"_s, "echo not today\nexit 1\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    choose(app, u"Commit 2"_s, revertEntry);

    QTRY_VERIFY2(failure(app).contains(u"not today"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"“Commit 2” could not be reverted"_s), qPrintable(failure(app)));
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"Commit 1.txt"_s), "uncommitted\n");
    QCOMPARE(notice(app), QString());
}

void TestCherryPick::failedCherryPickCanBeContinued()
{
    const TestRepository repository = Fixtures::merged();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s, u"main~1"_s});
    repository.setHook(u"prepare-commit-msg"_s, "echo not today\nexit 1\n");
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    choose(app, u"Feature work"_s, cherryPickEntry);

    QTRY_VERIFY2(failure(app).contains(u"not today"_s), qPrintable(failure(app)));
    app.press(Qt::Key_Escape);
    repository.setHook(u"prepare-commit-msg"_s, "exit 0\n");
    press(app, u"Continue"_s);
    QTRY_COMPARE(branchSubjects(repository).first(), u"Feature work"_s);
    QTRY_COMPARE(notice(app), QString());
}

namespace
{
QListWidget *parentList(const AppDriver &app)
{
    return app.find<QListWidget>(u"mainlineParents"_s);
}
}

void TestCherryPick::mergeNeedsMainline_data()
{
    QTest::addColumn<QString>("entry");
    QTest::addColumn<int>("parent");
    QTest::addColumn<QString>("subject");
    QTest::addColumn<QStringList>("files");
    // "Merge feature" has the parents "Main work" and "Feature work".
    QTest::newRow("cherry-pick, first") << cherryPickEntry << 0 << u"Merge feature"_s << QStringList{u"Base.txt"_s, u"Feature work.txt"_s};
    QTest::newRow("cherry-pick, second") << cherryPickEntry << 1 << u"Merge feature"_s << QStringList{u"Base.txt"_s, u"Main work.txt"_s};
    QTest::newRow("revert, first") << revertEntry << 0 << u"Revert \"Merge feature\""_s << QStringList{u"Base.txt"_s, u"Main work.txt"_s};
    QTest::newRow("revert, second") << revertEntry << 1 << u"Revert \"Merge feature\""_s << QStringList{u"Base.txt"_s, u"Feature work.txt"_s};
}

void TestCherryPick::mergeNeedsMainline()
{
    QFETCH(const QString, entry);
    QFETCH(const int, parent);
    QFETCH(const QString, subject);
    QFETCH(const QStringList, files);
    const TestRepository repository = Fixtures::merged();
    if (entry == cherryPickEntry) {
        repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s, u"feature~1"_s});
    }
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    choose(app, u"Merge feature"_s, entry);

    QTRY_VERIFY(parentList(app));
    QCOMPARE(parentList(app)->count(), 2);
    QVERIFY2(parentList(app)->item(0)->text().contains(u"Main work"_s), qPrintable(parentList(app)->item(0)->text()));
    QVERIFY2(parentList(app)->item(1)->text().contains(u"Feature work"_s), qPrintable(parentList(app)->item(1)->text()));
    // There is no right choice to suggest.
    auto *accept = app.find<QPushButton>(u"acceptButton"_s);
    QVERIFY(accept);
    QVERIFY(!accept->isEnabled());
    app.press(Qt::Key_Return);
    QVERIFY(parentList(app));
    QCOMPARE(state(repository), before);

    parentList(app)->setCurrentRow(parent);
    QVERIFY(accept->isEnabled());
    app.press(Qt::Key_Return);

    QTRY_COMPARE(branchSubjects(repository).first(), subject);
    QCOMPARE(repository.git({u"ls-tree"_s, u"--name-only"_s, u"HEAD"_s}).split(u'\n'), files);
    QCOMPARE(repository.git({u"log"_s, u"-1"_s, u"--format=%P"_s}).count(u' '), 0);
    QTRY_VERIFY(!app.message().isEmpty());
    QCOMPARE(failure(app), QString());
}

void TestCherryPick::mainlineCanBeCancelled()
{
    const TestRepository repository = Fixtures::merged();
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    choose(app, u"Merge feature"_s, revertEntry);
    QTRY_VERIFY(parentList(app));
    parentList(app)->setCurrentRow(0);

    app.press(Qt::Key_Escape);

    QTRY_VERIFY(!parentList(app));
    QCOMPARE(state(repository), before);
    QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Merge…"_s)->isEnabled());
}

void TestCherryPick::refusesIfHeadHasMoved_data()
{
    addBothActions();
}

void TestCherryPick::refusesIfHeadHasMoved()
{
    QFETCH(const QString, entry);
    const TestRepository repository = Fixtures::conflicting();
    repository.git({u"branch"_s, u"release"_s, u"topic~1"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    repository.git({u"switch"_s, u"--quiet"_s, u"release"_s});
    const QString before = state(repository);
    choose(app, u"Topic work"_s, entry);

    QTRY_VERIFY2(failure(app).contains(u"HEAD has changed"_s), qPrintable(failure(app) + app.message()));
    QCOMPARE(state(repository), before);
}

APP_TEST_MAIN(TestCherryPick)
#include "test_cherrypick.moc"
