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
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>

using namespace Qt::StringLiterals;

class TestMerge : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void fastForwards();
    void createsMergeCommit();
    void squashes();
    void squashThatChangesNothing();
    void dialogChoiceBeatsConfiguration();
    void alreadyUpToDate_data();
    void alreadyUpToDate();
    void mergesCommitWithoutBranch();
    void mergesBranchNamedLikeTag();
    void mergesFromLeftPanel();
    void choosesBranchWhenHeadIsSelected();
    void cancellingChangesNothing();
    void offeredOnlyWhereItApplies();
    void notOfferedWithoutCurrentBranch_data();
    void notOfferedWithoutCurrentBranch();
    void conflictShowsNoticeUntilContinued();
    void squashConflictHasNothingToContinue();
    void failureIsExplained();
    void refusesIfHeadHasMoved();
    void failedHookLeavesMergeToContinue();
    void recognisesMergeStartedOutside();
    void recognisesMergeInLinkedWorktree();
    void noticeFollowsRepository();
    void abortRestoresPreviousState();
    void abortNeedsConfirmation_data();
    void abortNeedsConfirmation();
    void abortStopsIfMergeWasReplaced();
    void recognisesOtherOperations_data();
    void recognisesOtherOperations();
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

/// From now on, a commit made by an editor leaves a trace.
void setTracedEditor(const TestRepository &repository)
{
    repository.git({u"config"_s, u"core.editor"_s, u"touch '%1'; true"_s.arg(repository.path(u".git/editor-opened"_s))});
}

bool editorOpened(const TestRepository &repository)
{
    return QFile::exists(repository.path(u".git/editor-opened"_s));
}

QByteArray contents(const TestRepository &repository, const QString &file)
{
    QFile opened(repository.path(file));
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : QByteArray();
}

/// Every ref, HEAD, and every uncommitted change.
QString state(const TestRepository &repository)
{
    return repository.git({u"for-each-ref"_s}) + u'\n' + repository.git({u"status"_s, u"--porcelain=v2"_s, u"--branch"_s});
}

QStringList parents(const TestRepository &repository)
{
    return repository.git({u"log"_s, u"-1"_s, u"--format=%P"_s}).split(u' ', Qt::SkipEmptyParts);
}

QString headMessage(const TestRepository &repository)
{
    return repository.git({u"log"_s, u"-1"_s, u"--format=%B"_s}).trimmed();
}

QStringList stagedFiles(const TestRepository &repository)
{
    return repository.git({u"diff"_s, u"--cached"_s, u"--name-only"_s}).split(u'\n', Qt::SkipEmptyParts);
}

/// Waits until the commits, the refs and any unfinished operation are loaded.
void waitUntilLoaded(const AppDriver &app)
{
    const auto refsShown = [&app] {
        const auto *tree = app.find<QAbstractItemView>(u"refsTree"_s);
        return tree && tree->model()->rowCount() > 0;
    };
    QTRY_VERIFY(refsShown());
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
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

bool isMergeEnabled(const AppDriver &app)
{
    const QAction *action = app.menuItem(u"Commands"_s, u"Merge…"_s);
    return action && action->isEnabled();
}

QString chosenSource(const AppDriver &app)
{
    const auto *source = app.find<QComboBox>(u"mergeSource"_s);
    return source ? source->currentText() : u"no dialog"_s;
}

/// Presses Ctrl+M on a commit, picks one of the three ways and accepts.
void merge(const AppDriver &app, const QString &commit, const QString &way = {})
{
    app.clickCommit(commit);
    QTRY_VERIFY(isMergeEnabled(app));
    app.press(Qt::CTRL | Qt::Key_M);
    QVERIFY(app.shows(u"mergeDialog"_s));
    if (!way.isEmpty()) {
        app.find<QRadioButton>(way)->click();
    }
    app.press(Qt::Key_Return);
}

QString confirmation(const AppDriver &app)
{
    const auto *box = app.find<QMessageBox>(u"confirmation"_s);
    return box ? box->text() + u'\n' + box->informativeText() : QString();
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}
}

void TestMerge::fastForwards()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.clickCommit(u"Topic work"_s);
    app.press(Qt::CTRL | Qt::Key_M);
    QCOMPARE(chosenSource(app), u"topic"_s);
    QVERIFY(app.find<QLabel>(u"mergeTarget"_s)->text().contains(u"main"_s));
    QVERIFY(app.find<QRadioButton>(u"mergeFastForward"_s)->isChecked());
    app.press(Qt::Key_Return);

    QTRY_VERIFY2(app.message().contains(u"“main” was fast-forwarded to “topic”"_s), qPrintable(app.message()));
    QCOMPARE(repository.id(u"main"_s), repository.id(u"topic"_s));
    QCOMPARE(repository.git({u"branch"_s, u"--show-current"_s}), u"main"_s);
    QCOMPARE(notice(app), QString());
}

void TestMerge::createsMergeCommit()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    const QString topic = repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    const QString before = repository.id();
    setTracedEditor(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Topic work"_s, u"mergeCommit"_s);

    QTRY_VERIFY2(app.message().contains(u"“topic” was merged into “main”"_s), qPrintable(app.message()));
    QCOMPARE(parents(repository), QStringList({before, topic}));
    QCOMPARE(headMessage(repository), u"Merge branch 'topic'"_s);
    QVERIFY(!editorOpened(repository));
    QTRY_COMPARE(app.subjects().value(0), u"Merge branch 'topic'"_s);
}

void TestMerge::squashes()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"One"_s);
    repository.commit(u"Two"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    const QString before = repository.id();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Two"_s, u"mergeSquash"_s);

    QTRY_VERIFY2(app.message().contains(u"staged"_s) && app.message().contains(u"“topic”"_s), qPrintable(app.message()));
    QCOMPARE(repository.id(), before);
    QCOMPARE(stagedFiles(repository), QStringList({u"One.txt"_s, u"Two.txt"_s}));
    QCOMPARE(notice(app), QString());
}

void TestMerge::squashThatChangesNothing()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"-m"_s, u"Empty"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Empty"_s, u"mergeSquash"_s);

    QTRY_VERIFY2(app.message().contains(u"no changes"_s), qPrintable(app.message()));
    QCOMPARE(state(repository), before);
}

void TestMerge::dialogChoiceBeatsConfiguration()
{
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"branch"_s, u"--force"_s, u"other"_s, u"topic~1"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"other"_s});
    repository.commit(u"Other work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"config"_s, u"merge.ff"_s, u"only"_s});
    repository.git({u"config"_s, u"branch.main.mergeOptions"_s, u"--squash --autostash"_s});
    // Nothing may be stashed without asking.
    repository.write(u"shared.txt"_s, "uncommitted\n");
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Other work"_s);
    QTRY_VERIFY2(app.message().contains(u"“other” was merged"_s), qPrintable(app.message() + failure(app)));
    QCOMPARE(parents(repository).size(), 2);

    merge(app, u"Topic work"_s);
    QTRY_VERIFY2(failure(app).contains(u"shared.txt"_s), qPrintable(failure(app)));
    QCOMPARE(contents(repository, u"shared.txt"_s), "uncommitted\n");
}

void TestMerge::alreadyUpToDate_data()
{
    QTest::addColumn<QString>("way");
    QTest::newRow("fast-forward") << u"mergeFastForward"_s;
    QTest::newRow("merge commit") << u"mergeCommit"_s;
    QTest::newRow("squash") << u"mergeSquash"_s;
}

void TestMerge::alreadyUpToDate()
{
    QFETCH(const QString, way);
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"old"_s, u"HEAD~1"_s});
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Commit 2"_s, way);

    QTRY_VERIFY2(app.message().contains(u"“main” already contains “old”"_s), qPrintable(app.message()));
    QCOMPARE(state(repository), before);
}

void TestMerge::mergesCommitWithoutBranch()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    const QString one = repository.commit(u"One"_s);
    repository.commit(u"Two"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.openCommitMenu(u"One"_s);
    app.choose(u"commitMenu"_s, u"Merge into Current Branch…"_s);
    QVERIFY2(chosenSource(app).contains(u"One"_s) && chosenSource(app).contains(one.first(7)), qPrintable(chosenSource(app)));
    app.press(Qt::Key_Return);

    QTRY_COMPARE(repository.id(), one);
    QTRY_VERIFY2(app.message().contains(one.first(7)), qPrintable(app.message()));
}

void TestMerge::mergesBranchNamedLikeTag()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"One"_s);
    repository.git({u"tag"_s, u"topic"_s});
    const QString two = repository.commit(u"Two"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Two"_s, u"mergeCommit"_s);

    QTRY_COMPARE(parents(repository).value(1), two);
}

void TestMerge::mergesFromLeftPanel()
{
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"branch"_s, u"other"_s, u"topic"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.openRefMenu(u"topic"_s);
    app.choose(u"refMenu"_s, u"Merge into Current Branch…"_s);
    QCOMPARE(chosenSource(app), u"topic"_s);
    app.press(Qt::Key_Escape);

    app.openRefMenu(u"main"_s);
    QVERIFY(app.disabledEntries(u"refMenu"_s).contains(u"Merge into Current Branch…"_s));
}

void TestMerge::choosesBranchWhenHeadIsSelected()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    const QString topic = repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.clickCommit(u"Working directory"_s);

    app.press(Qt::CTRL | Qt::Key_M);
    QCOMPARE(chosenSource(app), QString());
    auto *accept = app.find<QPushButton>(u"acceptButton"_s);
    QVERIFY(accept);
    QVERIFY(!accept->isEnabled());
    auto *source = app.find<QComboBox>(u"mergeSource"_s);
    QCOMPARE(source->findText(u"main"_s), -1);
    source->setCurrentText(u"topic"_s);
    QVERIFY(accept->isEnabled());
    accept->click();

    QTRY_COMPARE(repository.id(u"main"_s), topic);
}

void TestMerge::cancellingChangesNothing()
{
    const TestRepository repository = Fixtures::conflicting();
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    app.clickCommit(u"Topic work"_s);

    app.press(Qt::CTRL | Qt::Key_M);
    QVERIFY(app.shows(u"mergeDialog"_s));
    app.press(Qt::Key_Escape);

    QTRY_VERIFY(!app.shows(u"mergeDialog"_s));
    // Had a merge started, this would stay disabled until it finished.
    QVERIFY(isMergeEnabled(app));
    QCOMPARE(state(repository), before);
}

void TestMerge::offeredOnlyWhereItApplies()
{
    const TestRepository repository = Fixtures::conflicting();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    const QString entry = u"Merge into Current Branch…"_s;

    app.openCommitMenu(u"Topic work"_s);
    QTRY_VERIFY(app.enabledEntries(u"commitMenu"_s).contains(entry));
    app.press(Qt::Key_Escape);
    for (const QString &row : {u"Main work"_s, u"Working directory"_s, u"Commit index"_s}) {
        app.openCommitMenu(row);
        QVERIFY2(app.disabledEntries(u"commitMenu"_s).contains(entry), qPrintable(row));
        app.press(Qt::Key_Escape);
    }
}

void TestMerge::notOfferedWithoutCurrentBranch_data()
{
    QTest::addColumn<QString>("kind");
    QTest::newRow("detached HEAD") << u"detached"_s;
    QTest::newRow("bare") << u"bare"_s;
}

void TestMerge::notOfferedWithoutCurrentBranch()
{
    QFETCH(const QString, kind);
    const TestRepository repository = Fixtures::detachedHead();
    QString path = repository.path();
    if (kind == u"bare"_s) {
        path = newTemporaryDirectory() + u"/bare.git"_s;
        repository.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, repository.path(), path});
    }
    AppDriver app({path});
    waitUntilLoaded(app);
    app.clickCommit(u"Commit 3"_s);

    QVERIFY(app.menuItem(u"Commands"_s, u"Merge…"_s));
    QVERIFY(!isMergeEnabled(app));
    QCOMPARE(notice(app), QString());
}

void TestMerge::conflictShowsNoticeUntilContinued()
{
    const TestRepository repository = Fixtures::conflicting();
    const QString main = repository.id(u"main"_s);
    setTracedEditor(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Topic work"_s);

    QTRY_VERIFY2(notice(app).contains(u"“topic” into “main”"_s), qPrintable(notice(app)));
    QVERIFY2(notice(app).contains(u"1 file"_s), qPrintable(notice(app)));
    QCOMPARE(failure(app), QString());
    QVERIFY(noticeButton(app, u"Continue"_s));
    QVERIFY(!isButtonEnabled(app, u"Continue"_s));
    QTRY_VERIFY(isButtonEnabled(app, u"Abort…"_s));
    QVERIFY(!isMergeEnabled(app));

    // Resolved in the file only, Git still sees a conflict.
    repository.write(u"shared.txt"_s, "both\n");
    app.press(Qt::Key_F5);
    QTRY_VERIFY(!app.workingRows().isEmpty());
    QVERIFY(!isButtonEnabled(app, u"Continue"_s));

    repository.git({u"add"_s, u"shared.txt"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(app.workingRows().contains(u"Working directory: no changes"_s));
    QTRY_VERIFY(isButtonEnabled(app, u"Continue"_s));
    QVERIFY2(!notice(app).contains(u"1 file"_s), qPrintable(notice(app)));
    noticeButton(app, u"Continue"_s)->click();

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(parents(repository), QStringList({main, repository.id(u"topic"_s)}));
    QCOMPARE(headMessage(repository), u"Merge branch 'topic'"_s);
    QVERIFY(!editorOpened(repository));
    QTRY_VERIFY(isMergeEnabled(app));
}

void TestMerge::squashConflictHasNothingToContinue()
{
    const TestRepository repository = Fixtures::conflicting();
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Topic work"_s, u"mergeSquash"_s);

    QTRY_VERIFY2(notice(app).contains(u"1 file"_s), qPrintable(notice(app)));
    QCOMPARE(failure(app), QString());
    QVERIFY(!noticeButton(app, u"Continue"_s));
    QVERIFY(!noticeButton(app, u"Abort…"_s));

    repository.write(u"shared.txt"_s, "both\n");
    repository.git({u"add"_s, u"shared.txt"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(notice(app), QString());
}

void TestMerge::failureIsExplained()
{
    const TestRepository repository = Fixtures::conflicting();
    repository.write(u"shared.txt"_s, "uncommitted\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Topic work"_s);

    QTRY_VERIFY(!failure(app).isEmpty());
    const QString text = failure(app);
    QVERIFY2(text.contains(u"“topic” could not be merged into “main”"_s), qPrintable(text));
    QVERIFY2(text.contains(u"git merge "_s) && text.contains(u"shared.txt"_s), qPrintable(text));
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"shared.txt"_s), "uncommitted\n");
    QCOMPARE(notice(app), QString());
}

void TestMerge::failedHookLeavesMergeToContinue()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.setHook(u"pre-merge-commit"_s, "echo checks failed\nexit 1\n");
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    merge(app, u"Topic work"_s, u"mergeCommit"_s);

    QTRY_VERIFY2(failure(app).contains(u"checks failed"_s), qPrintable(failure(app)));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(isButtonEnabled(app, u"Continue"_s));

    // Continuing runs the ordinary commit hook. A failure keeps the merge.
    repository.setHook(u"pre-commit"_s, "echo still failing\nexit 1\n");
    noticeButton(app, u"Continue"_s)->click();
    QTRY_VERIFY2(failure(app).contains(u"still failing"_s), qPrintable(failure(app)));
    app.press(Qt::Key_Escape);

    repository.setHook(u"pre-commit"_s, "exit 0\n");
    QTRY_VERIFY(isButtonEnabled(app, u"Continue"_s));
    noticeButton(app, u"Continue"_s)->click();
    QTRY_COMPARE(parents(repository).size(), 2);
}

void TestMerge::recognisesMergeStartedOutside()
{
    const TestRepository repository = Fixtures::conflicting();
    {
        AppDriver app({repository.path()});
        waitUntilLoaded(app);
        QCOMPARE(notice(app), QString());
        gitThatStops(repository, {u"merge"_s, u"topic"_s});
        app.press(Qt::Key_F5);
        QTRY_VERIFY2(notice(app).contains(u"“topic” into “main”"_s), qPrintable(notice(app)));
    }
    // After a restart, and with nothing but the commit to name what is merged.
    const QString topic = repository.id(u"topic"_s);
    repository.git({u"branch"_s, u"-D"_s, u"topic"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY2(notice(app).contains(topic.first(7)), qPrintable(notice(app)));
    QTRY_VERIFY(isButtonEnabled(app, u"Abort…"_s));
}

void TestMerge::recognisesMergeInLinkedWorktree()
{
    const TestRepository main = Fixtures::conflicting();
    const QString path = newTemporaryDirectory() + u"/linked"_s;
    main.git({u"worktree"_s, u"add"_s, u"--quiet"_s, u"-b"_s, u"side"_s, path});
    const TestRepository linked = TestRepository::at(path);
    gitThatStops(linked, {u"merge"_s, u"topic"_s});
    AppDriver app({path});

    QTRY_VERIFY2(notice(app).contains(u"“topic” into “side”"_s), qPrintable(notice(app)));
    app.openWithPicker(main.path());
    QTRY_VERIFY(app.title().contains(u"(main)"_s));
    QTRY_VERIFY(isMergeEnabled(app));
    QCOMPARE(notice(app), QString());
}

void TestMerge::noticeFollowsRepository()
{
    const TestRepository repository = Fixtures::conflicting();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(!notice(app).isEmpty());

    app.press(Qt::CTRL | Qt::Key_W);

    QTRY_COMPARE(notice(app), QString());
    const QAction *abort = app.menuItem(u"Commands"_s, u"Abort Operation…"_s);
    QVERIFY(abort);
    QVERIFY(!abort->isEnabled());
}

void TestMerge::abortRestoresPreviousState()
{
    const TestRepository repository = Fixtures::conflicting();
    // Work that the merge doesn't touch, made before it.
    repository.write(u"Base.txt"_s, "uncommitted\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});
    waitUntilLoaded(app);
    merge(app, u"Topic work"_s);
    QTRY_VERIFY(isButtonEnabled(app, u"Abort…"_s));

    noticeButton(app, u"Abort…"_s)->click();
    QTRY_VERIFY(!confirmation(app).isEmpty());
    app.find<QPushButton>(u"confirmButton"_s)->click();

    QTRY_COMPARE(notice(app), QString());
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"shared.txt"_s), "main\n");
    QCOMPARE(contents(repository, u"Base.txt"_s), "uncommitted\n");
    QVERIFY(!QFile::exists(repository.path(u"Topic work.txt"_s)));
    QTRY_VERIFY(isMergeEnabled(app));
}

void TestMerge::abortNeedsConfirmation_data()
{
    QTest::addColumn<int>("key");
    QTest::newRow("Enter") << int(Qt::Key_Return);
    QTest::newRow("Escape") << int(Qt::Key_Escape);
}

void TestMerge::abortNeedsConfirmation()
{
    QFETCH(const int, key);
    const TestRepository repository = Fixtures::conflicting();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    repository.write(u"shared.txt"_s, "both\n");
    repository.git({u"add"_s, u"shared.txt"_s});
    const QString before = state(repository);
    AppDriver app({repository.path()});
    QTRY_VERIFY(isButtonEnabled(app, u"Abort…"_s));

    noticeButton(app, u"Abort…"_s)->click();
    QTRY_VERIFY(!confirmation(app).isEmpty());
    // The resolved conflict is work that would be lost.
    QVERIFY2(confirmation(app).contains(u"• shared.txt"_s), qPrintable(confirmation(app)));
    app.press(Qt::Key(key));

    QTRY_COMPARE(confirmation(app), QString());
    QTRY_VERIFY(isButtonEnabled(app, u"Continue"_s));
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"shared.txt"_s), "both\n");
}

void TestMerge::abortStopsIfMergeWasReplaced()
{
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s, u"topic"_s});
    const QString other = repository.commit(u"Other work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(isButtonEnabled(app, u"Abort…"_s));
    noticeButton(app, u"Abort…"_s)->click();
    QTRY_VERIFY(!confirmation(app).isEmpty());

    repository.git({u"merge"_s, u"--abort"_s});
    gitThatStops(repository, {u"merge"_s, u"other"_s});
    app.find<QPushButton>(u"confirmButton"_s)->click();

    QTRY_VERIFY2(failure(app).contains(u"changed"_s), qPrintable(failure(app)));
    QCOMPARE(repository.id(u"MERGE_HEAD"_s), other);
}

void TestMerge::recognisesOtherOperations_data()
{
    QTest::addColumn<QStringList>("command");
    QTest::addColumn<QString>("name");
    QTest::newRow("cherry-pick") << QStringList{u"cherry-pick"_s, u"topic"_s} << u"cherry-pick"_s;
    QTest::newRow("several cherry-picks, one committed by hand") << QStringList{u"cherry-pick"_s, u"topic"_s, u"extra"_s} << u"cherry-pick"_s;
    QTest::newRow("revert") << QStringList{u"revert"_s, u"topic~1"_s} << u"revert"_s;
    QTest::newRow("applying patches") << QStringList{u"am"_s, u"--3way"_s, u".git/topic.patch"_s} << u"patches"_s;
    QTest::newRow("stash") << QStringList{u"stash"_s, u"pop"_s} << u"conflict"_s;
}

void TestMerge::recognisesOtherOperations()
{
    QFETCH(const QStringList, command);
    QFETCH(const QString, name);
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"extra"_s, u"topic"_s});
    repository.commit(u"Extra work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"format-patch"_s, u"--quiet"_s, u"-1"_s, u"--output=.git/topic.patch"_s, u"topic"_s});
    if (command.first() == u"stash"_s) {
        repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
        repository.write(u"shared.txt"_s, "stashed\n");
        repository.git({u"stash"_s, u"--quiet"_s});
        repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    }
    gitThatStops(repository, command);
    if (command.contains(u"extra"_s)) {
        // This leaves a commit still to be picked, but no conflict and no CHERRY_PICK_HEAD.
        repository.write(u"shared.txt"_s, "both\n");
        repository.git({u"add"_s, u"--all"_s});
        repository.git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"By hand"_s});
    }
    const QString before = state(repository);
    AppDriver app({repository.path()});

    QTRY_VERIFY2(notice(app).contains(name), qPrintable(notice(app)));
    QTRY_VERIFY(!app.subjects().isEmpty());
    QVERIFY(!isMergeEnabled(app));
    const bool canBeFinished = command.first() == u"cherry-pick"_s || command.first() == u"revert"_s;
    QCOMPARE(noticeButton(app, u"Continue"_s) != nullptr, canBeFinished);
    QCOMPARE(noticeButton(app, u"Abort…"_s) != nullptr, canBeFinished);
    QCOMPARE(state(repository), before);
}

void TestMerge::refusesIfHeadHasMoved()
{
    const TestRepository repository = Fixtures::conflicting();
    repository.git({u"branch"_s, u"release"_s, u"topic~1"_s});
    AppDriver app({repository.path()});
    waitUntilLoaded(app);

    app.clickCommit(u"Topic work"_s);
    app.press(Qt::CTRL | Qt::Key_M);
    QVERIFY(app.shows(u"mergeDialog"_s));
    repository.git({u"switch"_s, u"--quiet"_s, u"release"_s});
    const QString before = state(repository);
    app.press(Qt::Key_Return);

    QTRY_VERIFY2(failure(app).contains(u"HEAD has changed"_s), qPrintable(failure(app) + app.message()));
    QCOMPARE(state(repository), before);
}

APP_TEST_MAIN(TestMerge)
#include "test_merge.moc"
