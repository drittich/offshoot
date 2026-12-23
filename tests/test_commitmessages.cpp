#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractButton>
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTreeWidget>

using namespace Qt::StringLiterals;

namespace
{
QString messageText(const AppDriver &app)
{
    const auto *edit = app.find<QPlainTextEdit>(u"commitMessage"_s);
    return edit ? edit->toPlainText() : QString();
}

QString hint(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"commitHint"_s);
    return label ? label->text() : QString();
}

QAbstractButton *button(const AppDriver &app, const QString &name)
{
    return app.find<QAbstractButton>(name);
}

bool canCommit(const AppDriver &app)
{
    return button(app, u"commit"_s) && button(app, u"commit"_s)->isEnabled();
}

void activate(QWidget *window)
{
    QVERIFY(window);
    window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(window));
}

/// Opens the Commit window from the main one and waits until it has read everything.
void openCommitWindow(const AppDriver &app)
{
    activate(app.window());
    QTRY_VERIFY(!app.workingRows().isEmpty());
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(app.shows(u"commitWindow"_s));
    activate(app.find(u"commitWindow"_s));
    QTRY_VERIFY(!hint(app).isEmpty() || canCommit(app));
}

void closeCommitWindow(const AppDriver &app)
{
    activate(app.find(u"commitWindow"_s));
    app.press(Qt::CTRL | Qt::Key_W);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
}

void typeMessage(const AppDriver &app, const QString &text)
{
    app.press(Qt::CTRL | Qt::Key_4);
    app.press(Qt::CTRL | Qt::Key_A);
    app.find<QPlainTextEdit>(u"commitMessage"_s)->insertPlainText(text);
}

void click(const AppDriver &app, const QString &name)
{
    QTRY_VERIFY(button(app, name) && button(app, name)->isEnabled());
    // A style may react only to the start of a check box, where its box is.
    QTest::mouseClick(button(app, name), Qt::LeftButton, {}, QPoint(8, button(app, name)->height() / 2));
}

/// Chooses to amend and waits for the message of the last commit.
void startAmending(const AppDriver &app, const QString &expected)
{
    click(app, u"amend"_s);
    QTRY_COMPARE(messageText(app), expected);
}

void stageFile(const TestRepository &repository, const QString &name)
{
    repository.write(name, "new\n");
    repository.git({u"add"_s, name});
}

QString lastMessage(const TestRepository &repository)
{
    return repository.git({u"log"_s, u"-1"_s, u"--format=%B"_s}).trimmed();
}

QString filesOf(const TestRepository &repository, const QString &revision)
{
    return repository.git({u"show"_s, u"--name-only"_s, u"--format="_s, revision});
}

int commitCount(const TestRepository &repository)
{
    return repository.git({u"rev-list"_s, u"--count"_s, u"HEAD"_s}).toInt();
}

/// Makes the current commit one that is also on the branch origin/main.
void pretendPushed(const TestRepository &repository)
{
    repository.git({u"update-ref"_s, u"refs/remotes/origin/main"_s, u"HEAD"_s});
}

/// Branches main and topic, which both changed the file "both".
TestRepository diverged()
{
    TestRepository repository;
    repository.write(u"both"_s, "base\n");
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.write(u"both"_s, "theirs\n");
    repository.commit(u"Theirs"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"both"_s, "ours\n");
    repository.commit(u"Ours"_s);
    return repository;
}
}

class TestCommitMessages : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void unfinishedMessageIsKept();
    void committedMessageIsForgotten();
    void messageSurvivesAFailureAfterTheRepositoryWasClosed();
    void messageIsForgottenWhenTheCommitSucceedsLater();
    void amendsMessageAndContents();
    void amendingWarnsIfTheCommitIsOnARemote();
    void amendingKeepsBothMessages();
    void amendingFollowsTheLastCommit();
    void amendingNeedsAChange();
    void amendingIsNotOfferedDuringAMerge();
    void recentMessagesCanBeChosen();
    void mergeMessageIsFilledIn();
    void squashMessageIsFilledIn();
    void createsFixupAndSquashCommits();
    void correctionsExplainWhatIsMissing();
    void correctionsRefuseIfHeadHasMoved();
};

void TestCommitMessages::unfinishedMessageIsKept()
{
    const TestRepository repository = Fixtures::linear();
    const TestRepository other = Fixtures::linear();
    const QString text = u"Unfinished, \"with\" $HOME\n\n  indented; [x]=y\\n\n# 100 % Grüße 🎉\n"_s;
    {
        AppDriver app({repository.path()});
        openCommitWindow(app);
        typeMessage(app, text);
        closeCommitWindow(app);
        openCommitWindow(app);
        QCOMPARE(messageText(app), text);

        // Opening another repository closes the window.
        activate(app.window());
        app.openWithPicker(other.path());
        QTRY_VERIFY(!app.shows(u"commitWindow"_s));
        openCommitWindow(app);
        QCOMPARE(messageText(app), QString());
    }
    {
        AppDriver app({repository.path()});
        openCommitWindow(app);
        QCOMPARE(messageText(app), text);
        typeMessage(app, u"Changed"_s);
        // The main window closes the others.
        app.window()->close();
        QVERIFY(!app.shows(u"commitWindow"_s));
    }
    {
        AppDriver app({repository.path()});
        openCommitWindow(app);
        QCOMPARE(messageText(app), u"Changed"_s);
        typeMessage(app, {});
        app.press(Qt::Key_Delete);
        closeCommitWindow(app);
        openCommitWindow(app);
        QCOMPARE(messageText(app), QString());
    }
    QCOMPARE(repository.git({u"status"_s, u"--porcelain"_s, u"--ignored"_s}), QString());
}

void TestCommitMessages::committedMessageIsForgotten()
{
    const TestRepository repository = Fixtures::linear();
    stageFile(repository, u"new"_s);
    AppDriver app({repository.path()});
    openCommitWindow(app);
    typeMessage(app, u"Done"_s);
    closeCommitWindow(app);
    openCommitWindow(app);
    QTRY_VERIFY(canCommit(app));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QCOMPARE(lastMessage(repository), u"Done"_s);

    openCommitWindow(app);
    QCOMPARE(messageText(app), QString());
    click(app, u"recentMessages"_s);
    QTRY_COMPARE(app.enabledEntries(u"recentMessagesMenu"_s).count(u"Done"_s), 1);
}

void TestCommitMessages::messageSurvivesAFailureAfterTheRepositoryWasClosed()
{
    const TestRepository repository = Fixtures::linear();
    stageFile(repository, u"new"_s);
    // It waits until the test lets it go on, then fails.
    repository.setHook(u"pre-commit"_s, "touch .git/waiting\nwhile [ ! -e .git/go-on ]; do sleep 0.02; done\nexit 1\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    typeMessage(app, u"Precious"_s);
    QTRY_VERIFY(canCommit(app));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(QFile::exists(repository.path(u".git/waiting"_s)));

    activate(app.window());
    app.press(Qt::CTRL | Qt::Key_W);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    repository.write(u".git/go-on"_s, "");
    QTRY_VERIFY(app.shows(u"failureDialog"_s));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(u"failureDialog"_s));

    app.window()->openRepository(repository.path());
    openCommitWindow(app);
    QCOMPARE(messageText(app), u"Precious"_s);
    QCOMPARE(lastMessage(repository), u"Commit 3"_s);
}

void TestCommitMessages::messageIsForgottenWhenTheCommitSucceedsLater()
{
    const TestRepository repository = Fixtures::linear();
    stageFile(repository, u"new"_s);
    repository.setHook(u"pre-commit"_s, "touch .git/waiting\nwhile [ ! -e .git/go-on ]; do sleep 0.02; done\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    typeMessage(app, u"Slow"_s);
    QTRY_VERIFY(canCommit(app));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(QFile::exists(repository.path(u".git/waiting"_s)));
    activate(app.window());
    app.press(Qt::CTRL | Qt::Key_W);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));

    // The new window has the message as long as the commit could still fail.
    app.window()->openRepository(repository.path());
    QTRY_VERIFY(!app.workingRows().isEmpty());
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(app.shows(u"commitWindow"_s));
    QCOMPARE(messageText(app), u"Slow"_s);
    QTRY_VERIFY(app.find(u"stagedFiles"_s)->findChild<QTreeWidget *>(u"fileList"_s)->topLevelItemCount() > 0);
    repository.write(u".git/go-on"_s, "");
    QTRY_COMPARE(lastMessage(repository), u"Slow"_s);
    QTRY_COMPARE(messageText(app), QString());
}

void TestCommitMessages::amendsMessageAndContents()
{
    const TestRepository repository = Fixtures::linear();
    const QString parent = repository.id(u"HEAD~1"_s);
    repository.git({u"commit"_s, u"--quiet"_s, u"--amend"_s, u"--message=Commit 3"_s, u"--message=#5 needs this"_s, u"--author=Ann <ann@example.com>"_s});
    const QString original = u"Commit 3\n\n#5 needs this"_s;
    AppDriver app({repository.path()});

    // Only the message.
    openCommitWindow(app);
    startAmending(app, original);
    typeMessage(app, u"Better"_s);
    QTRY_VERIFY(canCommit(app));
    click(app, u"commit"_s);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QCOMPARE(lastMessage(repository), u"Better"_s);
    QCOMPARE(filesOf(repository, u"HEAD"_s), u"Commit 3.txt"_s);
    QTRY_COMPARE(app.subjects().value(0), u"Better"_s);

    // Only the contents.
    stageFile(repository, u"new"_s);
    openCommitWindow(app);
    QCOMPARE(messageText(app), QString());
    startAmending(app, u"Better"_s);
    QTRY_VERIFY(canCommit(app));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QCOMPARE(lastMessage(repository), u"Better"_s);
    QCOMPARE(filesOf(repository, u"HEAD"_s), u"Commit 3.txt\nnew"_s);

    QCOMPARE(repository.id(u"HEAD~1"_s), parent);
    QCOMPARE(repository.git({u"log"_s, u"-1"_s, u"--format=%an"_s}), u"Ann"_s);
}

void TestCommitMessages::amendingWarnsIfTheCommitIsOnARemote()
{
    const TestRepository repository = Fixtures::linear();
    pretendPushed(repository);
    const QString head = repository.id();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    startAmending(app, u"Commit 3"_s);
    typeMessage(app, u"Rewritten"_s);
    QTRY_VERIFY(canCommit(app));

    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Escape}) {
        app.press(Qt::CTRL | Qt::Key_Return);
        QTRY_VERIFY(app.shows(u"confirmation"_s));
        const auto *box = app.find<QMessageBox>(u"confirmation"_s);
        QVERIFY2(box->informativeText().contains(u"origin/main"_s), qPrintable(box->informativeText()));
        QCOMPARE(box->parentWidget(), app.find(u"commitWindow"_s));
        activate(app.find(u"confirmation"_s));
        app.press(key);
        QTRY_VERIFY(!app.shows(u"confirmation"_s));
        QCOMPARE(repository.id(), head);
        activate(app.find(u"commitWindow"_s));
        QCOMPARE(messageText(app), u"Rewritten"_s);
    }

    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(app.shows(u"confirmation"_s));
    click(app, u"confirmButton"_s);
    QTRY_COMPARE(app.subjects().value(0), u"Rewritten"_s);
    QCOMPARE(commitCount(repository), 3);
}

void TestCommitMessages::amendingKeepsBothMessages()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    typeMessage(app, u"Next commit"_s);
    startAmending(app, u"Commit 3"_s);
    typeMessage(app, u"Commit three"_s);
    click(app, u"amend"_s);
    QTRY_COMPARE(messageText(app), u"Next commit"_s);
    closeCommitWindow(app);

    openCommitWindow(app);
    QCOMPARE(messageText(app), u"Next commit"_s);
    startAmending(app, u"Commit three"_s);
    QTRY_VERIFY(canCommit(app));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QCOMPARE(lastMessage(repository), u"Commit three"_s);

    // The other one is still unfinished.
    openCommitWindow(app);
    QCOMPARE(messageText(app), u"Next commit"_s);
}

void TestCommitMessages::amendingFollowsTheLastCommit()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    startAmending(app, u"Commit 3"_s);
    typeMessage(app, u"For the third"_s);
    QTRY_VERIFY(canCommit(app));

    // A commit made elsewhere is never amended by mistake.
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=Elsewhere"_s});
    const QString head = repository.id();
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(app.shows(u"failureDialog"_s));
    QCOMPARE(repository.id(), head);
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(!app.shows(u"failureDialog"_s));

    activate(app.find(u"commitWindow"_s));
    QTRY_COMPARE(messageText(app), u"Elsewhere"_s);
    QVERIFY2(app.message().contains(u"Recent Messages"_s), qPrintable(app.message()));
    click(app, u"recentMessages"_s);
    QTRY_VERIFY(app.enabledEntries(u"recentMessagesMenu"_s).contains(u"For the third"_s));
}

void TestCommitMessages::amendingNeedsAChange()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    startAmending(app, u"Commit 3"_s);
    QTRY_VERIFY(hint(app).contains(u"to amend"_s));
    QVERIFY(!canCommit(app));

    const TestRepository empty = Fixtures::empty();
    app.window()->openRepository(empty.path());
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    openCommitWindow(app);
    QVERIFY(!button(app, u"amend"_s)->isEnabled());
}

void TestCommitMessages::amendingIsNotOfferedDuringAMerge()
{
    const TestRepository repository = diverged();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    startAmending(app, u"Ours"_s);
    repository.git({u"-c"_s, u"alias.try=!git merge --quiet topic >/dev/null || true"_s, u"try"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(!button(app, u"amend"_s)->isEnabled());
    QVERIFY(!button(app, u"amend"_s)->isChecked());
    QTRY_VERIFY(messageText(app).startsWith(u"Merge branch 'topic'"_s));
}

void TestCommitMessages::recentMessagesCanBeChosen()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=Fish & chips"_s, u"--message=With a body"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=Commit 1"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    typeMessage(app, u"Typed"_s);
    click(app, u"recentMessages"_s);
    QTRY_VERIFY(app.shows(u"recentMessagesMenu"_s));
    const QStringList entries = app.enabledEntries(u"recentMessagesMenu"_s);
    QCOMPARE(entries.size(), 4);
    QCOMPARE(entries.first(), u"Commit 1"_s);
    QVERIFY2(entries[1].startsWith(u"Fish"_s), qPrintable(entries[1]));
    app.choose(u"recentMessagesMenu"_s, entries[1]);
    QTRY_COMPARE(messageText(app), u"Fish & chips\n\nWith a body"_s);

    app.press(QKeySequence::Undo);
    QCOMPARE(messageText(app), u"Typed"_s);
}

void TestCommitMessages::mergeMessageIsFilledIn()
{
    const TestRepository repository = diverged();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    typeMessage(app, u"Something else"_s);
    repository.git({u"-c"_s, u"alias.try=!git merge --quiet topic >/dev/null || true"_s, u"try"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(messageText(app).startsWith(u"Merge branch 'topic'"_s));
    QVERIFY2(app.message().contains(u"kept"_s), qPrintable(app.message()));

    repository.write(u"both"_s, "resolved\n");
    repository.git({u"add"_s, u"both"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(canCommit(app));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    // Without Git's list of the files that were in conflict.
    QCOMPARE(lastMessage(repository), u"Merge branch 'topic'"_s);
    QCOMPARE(repository.id(u"HEAD^2"_s), repository.id(u"topic"_s));

    openCommitWindow(app);
    QCOMPARE(messageText(app), u"Something else"_s);
}

void TestCommitMessages::squashMessageIsFilledIn()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s, u"HEAD~1"_s});
    stageFile(repository, u"new"_s);
    repository.git({u"commit"_s, u"--quiet"_s, u"--message=Squash me"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"merge"_s, u"--quiet"_s, u"--squash"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_VERIFY(messageText(app).contains(u"Squash me"_s));
    QTRY_VERIFY(canCommit(app));

    // Changes to it are kept too.
    typeMessage(app, u"Topic, squashed"_s);
    closeCommitWindow(app);
    openCommitWindow(app);
    QCOMPARE(messageText(app), u"Topic, squashed"_s);
    QTRY_VERIFY(canCommit(app));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_COMPARE(app.subjects().value(0), u"Topic, squashed"_s);
}

void TestCommitMessages::createsFixupAndSquashCommits()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u".git/template"_s, "Template\n");
    repository.git({u"config"_s, u"commit.template"_s, u".git/template"_s});
    stageFile(repository, u"a"_s);
    repository.write(u"unstaged"_s, "stays\n");
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);

    app.clickCommit(u"Commit 2"_s);
    app.press(Qt::CTRL | Qt::Key_X);
    QTRY_COMPARE(app.subjects().value(0), u"fixup! Commit 2"_s);
    QCOMPARE(lastMessage(repository), u"fixup! Commit 2"_s);
    QCOMPARE(filesOf(repository, u"HEAD"_s), u"a"_s);

    stageFile(repository, u"b"_s);
    app.clickCommit(u"Commit 1"_s);
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_X);
    QTRY_COMPARE(app.subjects().value(0), u"squash! Commit 1"_s);
    QCOMPARE(lastMessage(repository), u"squash! Commit 1"_s);
    QCOMPARE(filesOf(repository, u"HEAD"_s), u"b"_s);
    QCOMPARE(repository.git({u"status"_s, u"--porcelain"_s}), u"?? unstaged"_s);
}

void TestCommitMessages::correctionsExplainWhatIsMissing()
{
    const TestRepository repository = diverged();
    repository.write(u"both"_s, "unstaged\n");
    const QString head = repository.id();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);

    app.clickCommit(u"Base"_s);
    app.press(Qt::CTRL | Qt::Key_X);
    QTRY_VERIFY2(app.message().contains(u"Nothing is staged"_s), qPrintable(app.message()));

    repository.git({u"add"_s, u"both"_s});
    app.openCommitMenu(u"Theirs"_s);
    app.choose(u"commitMenu"_s, u"Create Squash Commit"_s);
    QTRY_VERIFY2(app.message().contains(u"not part of the current branch"_s), qPrintable(app.message()));

    app.openCommitMenu(u"Commit index"_s);
    QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(u"Create Fixup Commit"_s));
    app.press(Qt::Key_Escape);
    QCOMPARE(repository.id(), head);
}

void TestCommitMessages::correctionsRefuseIfHeadHasMoved()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"other"_s});
    stageFile(repository, u"a"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);

    const QString head = repository.id();
    repository.git({u"switch"_s, u"--quiet"_s, u"other"_s});
    app.clickCommit(u"Commit 2"_s);
    app.press(Qt::CTRL | Qt::Key_X);
    QTRY_VERIFY(app.shows(u"failureDialog"_s));
    QCOMPARE(repository.id(u"other"_s), head);
}

APP_TEST_MAIN(TestCommitMessages)
#include "test_commitmessages.moc"
