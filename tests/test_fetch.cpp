#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDirIterator>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QStandardPaths>

#include <signal.h>

using namespace Qt::StringLiterals;

class TestFetch : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void quickFetchGetsNewCommits();
    void quickFetchUsesUpstreamOfCurrentBranch();
    void quickFetchAsksWhenRemoteIsUnclear();
    void fetchesChosenRemote();
    void fetchesAllRemotes();
    void prunesOnlyIfAsked_data();
    void prunesOnlyIfAsked();
    void unavailableWithoutRemotes();
    void failureShowsCommandAndOutput();
    void showsLiveOutput();
    void hungFetchCanBeCancelled_data();
    void hungFetchCanBeCancelled();
    void cancellingWhileRefsChangeLeavesNoLocks();
    void hungFetchCanBeCancelledToCloseWindow();
    void fetchThatIgnoresCancelIsKilled();
    void switchingRepositoryKeepsCancel();
    void sshPasswordComesFromPrompt();
    void httpsPasswordComesFromPrompt();
    void cancelledPromptFailsCleanly_data();
    void cancelledPromptFailsCleanly();
    void prefersKdePrompt();
    void hidesCredentialsInOutput_data();
    void hidesCredentialsInOutput();
};

namespace
{
/// Creates an executable shell script outside any repository and returns its path.
QString script(const QString &name, const QByteArray &content)
{
    const QString path = newTemporaryDirectory() + u'/' + name;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qFatal("Could not write a stub");
    }
    file.write("#!/bin/sh\n" + content);
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

/// Adds a remote with the branch main, holding what the repository has now plus one more commit.
QString addRemote(const TestRepository &repository, const QString &name, const QString &newSubject)
{
    const QString path = newTemporaryDirectory() + u"/remote.git"_s;
    repository.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, repository.path(), path});
    repository.git({u"remote"_s, u"add"_s, name, path});
    repository.git({u"fetch"_s, u"--quiet"_s, name});

    const QString clone = newTemporaryDirectory() + u"/colleague"_s;
    repository.git({u"clone"_s, u"--quiet"_s, path, clone});
    TestRepository colleague = TestRepository::at(clone);
    colleague.commit(newSubject);
    colleague.git({u"push"_s, u"--quiet"_s, u"origin"_s, u"main"_s});
    return path;
}

/// Makes git reach the remote through a stub in place of ssh, called with the host and the command to run there.
void useSsh(const TestRepository &repository, const QString &remote, const QString &path, const QByteArray &stub)
{
    repository.git({u"remote"_s, u"set-url"_s, remote, u"ssh://me@host.invalid"_s + path});
    repository.git({u"config"_s, u"ssh.variant"_s, u"simple"_s});
    repository.git({u"config"_s, u"core.sshCommand"_s, script(u"ssh"_s, stub)});
}

/// Makes git ask for a password as it does for HTTPS, then reads the remote directly.
void useHttps(const TestRepository &repository, const QString &remote, const QString &path)
{
    const QString helper = script(u"https"_s,
                                  "answer=$(printf 'protocol=https\\nhost=host.invalid\\n\\n' | git credential fill) || exit 1\n"
                                  "case \"$answer\" in *username=someone*password=s3cret*) ;; *) echo 'wrong password' >&2; exit 1 ;; esac\n"
                                  "exec \"$1\" \"$2\"\n");
    repository.git({u"config"_s, u"protocol.ext.allow"_s, u"always"_s});
    repository.git({u"remote"_s, u"set-url"_s, remote, u"ext::%1 %S %2"_s.arg(helper, path)});
}

/// Installs a stub that answers every prompt this way.
void setPrompt(const QByteArray &content)
{
    qputenv("SSH_ASKPASS", script(u"askpass"_s, content).toLocal8Bit());
}

void waitForHistory(const AppDriver &app, int count)
{
    QTRY_COMPARE(app.subjects().size(), count);
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
}

bool canFetch(const AppDriver &app)
{
    const QAction *action = app.menuItem(u"Commands"_s, u"Quick Fetch"_s);
    return action && action->isEnabled();
}

/// The output shown while a command runs.
QString progress(const AppDriver &app)
{
    const auto *output = app.find<QPlainTextEdit>(u"transferOutput"_s);
    return output ? output->toPlainText() : QString();
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

void quickFetch(const AppDriver &app)
{
    QTRY_VERIFY(canFetch(app));
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_Down);
}

void openFetchDialog(const AppDriver &app)
{
    QTRY_VERIFY(canFetch(app));
    app.menuItem(u"Commands"_s, u"Fetch…"_s)->trigger();
    QTRY_VERIFY(app.shows(u"fetchDialog"_s));
}

void click(const AppDriver &app, const QString &button)
{
    auto *found = app.find<QPushButton>(button);
    QVERIFY2(found && found->isEnabled(), qPrintable(button));
    found->click();
}

/// A stub's commands that note its process id in @p pidFile and then wait, as if nobody answered.
QByteArray hang(const QString &pidFile)
{
    // The time limit is only so that a failed test leaves nothing running.
    return "echo $$ >" + pidFile.toLocal8Bit() + "\nsleep 60\n";
}

/// The id a hanging stub has noted, or 0 if it hasn't started yet.
pid_t hangingProcess(const QString &pidFile)
{
    QFile file(pidFile);
    return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed().toInt() : 0;
}

/// What runs the command that git wants to run on the server.
const QByteArray connectToRemote = "exec sh -c \"$2\"\n";

QStringList lockFiles(const TestRepository &repository)
{
    QStringList files;
    QDirIterator iterator(repository.path(u".git"_s), {u"*.lock"_s}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        files << iterator.next();
    }
    return files;
}
}

void TestFetch::init()
{
    qputenv("SSH_ASKPASS", "/bin/false");
}

void TestFetch::quickFetchGetsNewCommits()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s, u"From a colleague"_s);
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_COMPARE(app.subjects().value(0), u"From a colleague"_s);
    QCOMPARE(repository.id(u"main"_s), repository.id(u"origin/main~1"_s));
    QTRY_VERIFY(!app.shows(u"transferDialog"_s));
    QVERIFY(canFetch(app));
}

void TestFetch::quickFetchUsesUpstreamOfCurrentBranch()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s, u"On origin"_s);
    addRemote(repository, u"fork/me"_s, u"On the fork"_s);
    repository.git({u"branch"_s, u"--quiet"_s, u"--set-upstream-to=fork/me/main"_s});
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_COMPARE(app.subjects().value(0), u"On the fork"_s);
    QCOMPARE(repository.id(u"origin/main"_s), repository.id(u"main"_s));
}

void TestFetch::quickFetchAsksWhenRemoteIsUnclear()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"one"_s, u"On one"_s);
    addRemote(repository, u"two"_s, u"On two"_s);
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_VERIFY(app.shows(u"fetchDialog"_s));
    QCOMPARE(app.find<QComboBox>(u"fetchRemote"_s)->currentText(), u"All remotes"_s);
}

void TestFetch::fetchesChosenRemote()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s, u"On origin"_s);
    addRemote(repository, u"fork"_s, u"On the fork"_s);
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    openFetchDialog(app);
    auto *remotes = app.find<QComboBox>(u"fetchRemote"_s);
    QCOMPARE(remotes->currentText(), u"origin"_s);
    remotes->setCurrentText(u"fork"_s);
    click(app, u"acceptButton"_s);

    QTRY_COMPARE(app.subjects().value(0), u"On the fork"_s);
    QCOMPARE(app.subjects().size(), 4);
}

void TestFetch::fetchesAllRemotes()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s, u"On origin"_s);
    addRemote(repository, u"fork"_s, u"On the fork"_s);
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    openFetchDialog(app);
    app.find<QComboBox>(u"fetchRemote"_s)->setCurrentText(u"All remotes"_s);
    click(app, u"acceptButton"_s);

    QTRY_COMPARE(app.subjects().size(), 5);
    QVERIFY(app.subjects().contains(u"On origin"_s));
    QVERIFY(app.subjects().contains(u"On the fork"_s));
}

void TestFetch::prunesOnlyIfAsked_data()
{
    QTest::addColumn<QString>("setting");
    QTest::addColumn<bool>("suggested");
    QTest::addColumn<bool>("prune");
    QTest::newRow("asked") << QString() << false << true;
    QTest::newRow("not asked") << QString() << false << false;
    QTest::newRow("configured") << u"fetch.prune"_s << true << true;
    QTest::newRow("configured for the remote, but declined") << u"remote.origin.prune"_s << true << false;
}

void TestFetch::prunesOnlyIfAsked()
{
    QFETCH(const QString, setting);
    QFETCH(const bool, suggested);
    QFETCH(const bool, prune);
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s, u"New"_s);
    repository.git({u"update-ref"_s, u"refs/remotes/origin/deleted"_s, u"main"_s});
    if (!setting.isEmpty()) {
        repository.git({u"config"_s, setting, u"yes"_s});
    }
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    openFetchDialog(app);
    auto *checkBox = app.find<QCheckBox>(u"prune"_s);
    QCOMPARE(checkBox->isChecked(), suggested);
    checkBox->setChecked(prune);
    click(app, u"acceptButton"_s);

    QTRY_COMPARE(app.subjects().size(), 4);
    const QString left = repository.git({u"for-each-ref"_s, u"--format=%(refname)"_s, u"refs/remotes/origin/deleted"_s});
    QCOMPARE(left.isEmpty(), prune);
}

void TestFetch::unavailableWithoutRemotes()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    QVERIFY(!canFetch(app));
    QVERIFY(!app.menuItem(u"Commands"_s, u"Fetch…"_s)->isEnabled());
}

void TestFetch::failureShowsCommandAndOutput()
{
    const TestRepository repository = Fixtures::linear();
    const QString missing = newTemporaryDirectory() + u"/missing.git"_s;
    repository.git({u"remote"_s, u"add"_s, u"origin"_s, missing});
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"“origin” could not be fetched"_s), qPrintable(failure(app)));
    QVERIFY2(failure(app).contains(u"git fetch "_s) && failure(app).contains(missing), qPrintable(failure(app)));
    QTRY_VERIFY(!app.shows(u"transferDialog"_s));
}

void TestFetch::showsLiveOutput()
{
    const TestRepository repository = Fixtures::linear();
    const QString path = addRemote(repository, u"origin"_s, u"New"_s);
    const QString marker = newTemporaryDirectory() + u"/continue"_s;
    useSsh(repository,
           u"origin"_s,
           path,
           "printf 'Welcome\\nCounting 10%%\\rCounting 50%%\\r' >&2\n"
           "for i in $(seq 600); do [ -e "
               + marker.toLocal8Bit() + " ] && break; sleep 0.05; done\n" + connectToRemote);
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_VERIFY2(progress(app).contains(u"Counting 50%"_s), qPrintable(progress(app)));
    QVERIFY(progress(app).startsWith(u"git fetch "_s));
    QVERIFY(progress(app).contains(u"Welcome\n"_s));
    QVERIFY(!progress(app).contains(u"10%"_s));
    // The rest of the window can be used meanwhile, except to change the repository.
    app.clickCommit(u"Commit 1"_s);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Commit 1"_s});
    QVERIFY(!canFetch(app));
    QVERIFY(!app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());

    QVERIFY(QFile(marker).open(QIODevice::WriteOnly));
    QTRY_COMPARE(app.subjects().value(0), u"New"_s);
}

void TestFetch::hungFetchCanBeCancelled_data()
{
    QTest::addColumn<bool>("atPrompt");
    QTest::addColumn<bool>("withEscape");
    QTest::newRow("network, Cancel") << false << false;
    QTest::newRow("network, Escape") << false << true;
    QTest::newRow("open password prompt") << true << false;
}

void TestFetch::hungFetchCanBeCancelled()
{
    QFETCH(const bool, atPrompt);
    QFETCH(const bool, withEscape);
    const TestRepository repository = Fixtures::linear();
    const QString path = addRemote(repository, u"origin"_s, u"New"_s);
    const QString pidFile = newTemporaryDirectory() + u"/pid"_s;
    if (atPrompt) {
        useHttps(repository, u"origin"_s, path);
        setPrompt(hang(pidFile));
    } else {
        useSsh(repository, u"origin"_s, path, hang(pidFile));
    }
    AppDriver app({repository.path()});
    waitForHistory(app, 3);
    quickFetch(app);
    QTRY_VERIFY(hangingProcess(pidFile) > 0);

    if (withEscape) {
        app.press(Qt::Key_Escape);
    } else {
        click(app, u"transferCancel"_s);
    }

    QTRY_VERIFY(!app.shows(u"transferDialog"_s));
    // What git started has ended too, so no prompt is left behind.
    QTRY_VERIFY(::kill(hangingProcess(pidFile), 0) != 0);
    QCOMPARE(failure(app), QString());
    QCOMPARE(lockFiles(repository), QStringList());
    repository.git({u"fsck"_s});
    repository.git({u"remote"_s, u"set-url"_s, u"origin"_s, path});
    quickFetch(app);
    QTRY_COMPARE(app.subjects().value(0), u"New"_s);
}

void TestFetch::cancellingWhileRefsChangeLeavesNoLocks()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s, u"New"_s);
    const QString pidFile = newTemporaryDirectory() + u"/pid"_s;
    repository.setHook(u"reference-transaction"_s, "[ \"$1\" = prepared ] || exit 0\n" + hang(pidFile));
    AppDriver app({repository.path()});
    waitForHistory(app, 3);
    quickFetch(app);
    QTRY_VERIFY(hangingProcess(pidFile) > 0);
    QVERIFY(!lockFiles(repository).isEmpty());

    click(app, u"transferCancel"_s);

    QTRY_VERIFY(!app.shows(u"transferDialog"_s));
    QCOMPARE(lockFiles(repository), QStringList());
    repository.setHook(u"reference-transaction"_s, "exit 0\n");
    quickFetch(app);
    QTRY_COMPARE(app.subjects().value(0), u"New"_s);
}

void TestFetch::hungFetchCanBeCancelledToCloseWindow()
{
    const TestRepository repository = Fixtures::linear();
    const QString path = addRemote(repository, u"origin"_s, u"New"_s);
    const QString pidFile = newTemporaryDirectory() + u"/pid"_s;
    useSsh(repository, u"origin"_s, path, hang(pidFile));
    AppDriver app({repository.path()});
    waitForHistory(app, 3);
    quickFetch(app);
    QTRY_VERIFY(hangingProcess(pidFile) > 0);

    app.window()->close();
    QVERIFY(app.shows(u"mainWindow"_s));
    QVERIFY2(app.message().contains(u"will close"_s), qPrintable(app.message()));
    auto *cancel = app.window()->findChild<QAction *>(u"cancelAndClose"_s);
    QVERIFY(cancel);
    cancel->trigger();

    QTRY_VERIFY(!app.shows(u"mainWindow"_s));
    QTRY_VERIFY(::kill(hangingProcess(pidFile), 0) != 0);
}

void TestFetch::fetchThatIgnoresCancelIsKilled()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s, u"New"_s);
    const QString pidFile = newTemporaryDirectory() + u"/pid"_s;
    const QByteArray git = QStandardPaths::findExecutable(u"git"_s).toLocal8Bit();
    // Real git ends when asked, so this stands in for one that is stuck.
    const QString stuck = script(u"git"_s,
                                 "[ \"$1\" = fetch ] || exec " + git + " \"$@\"\ntrap '' TERM\necho $$ >" + pidFile.toLocal8Bit()
                                     + "\nfor i in $(seq 60); do sleep 1; done\n");
    const QByteArray path = qgetenv("PATH");
    const auto restorePath = qScopeGuard([path] {
        qputenv("PATH", path);
    });
    qputenv("PATH", QByteArray(QFileInfo(stuck).path().toLocal8Bit() + ':' + path));
    AppDriver app({repository.path()});
    waitForHistory(app, 3);
    quickFetch(app);
    QTRY_VERIFY(hangingProcess(pidFile) > 0);

    click(app, u"transferCancel"_s);

    QTRY_COMPARE(app.find<QLabel>(u"transferMessage"_s)->text(), u"Cancelling…"_s);
    QTRY_VERIFY_WITH_TIMEOUT(!app.shows(u"transferDialog"_s), 20000);
    QVERIFY(::kill(hangingProcess(pidFile), 0) != 0);
    QTRY_VERIFY(canFetch(app));
}

void TestFetch::switchingRepositoryKeepsCancel()
{
    const TestRepository repository = Fixtures::linear();
    const TestRepository other = Fixtures::linear(2);
    const QString path = addRemote(repository, u"origin"_s, u"New"_s);
    const QString pidFile = newTemporaryDirectory() + u"/pid"_s;
    useSsh(repository, u"origin"_s, path, hang(pidFile));
    AppDriver app({repository.path()});
    waitForHistory(app, 3);
    quickFetch(app);
    QTRY_VERIFY(hangingProcess(pidFile) > 0);

    app.window()->openRepository(other.path());
    QTRY_COMPARE(app.subjects().size(), 2);
    click(app, u"transferCancel"_s);

    QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());
    QVERIFY(!app.shows(u"transferDialog"_s));
}

void TestFetch::sshPasswordComesFromPrompt()
{
    const TestRepository repository = Fixtures::linear();
    const QString path = addRemote(repository, u"origin"_s, u"New"_s);
    // Like ssh, which uses the program only if it has no terminal or is told to.
    useSsh(repository,
           u"origin"_s,
           path,
           "[ \"$SSH_ASKPASS_REQUIRE\" = force ] || exit 1\n"
           "[ \"$(\"$SSH_ASKPASS\" \"$1's password: \")\" = s3cret ] || { echo 'Permission denied' >&2; exit 255; }\n"
               + connectToRemote);
    setPrompt("[ \"$1\" = \"me@host.invalid's password: \" ] && echo s3cret\n");
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_COMPARE(app.subjects().value(0), u"New"_s);
}

void TestFetch::httpsPasswordComesFromPrompt()
{
    const TestRepository repository = Fixtures::linear();
    useHttps(repository, u"origin"_s, addRemote(repository, u"origin"_s, u"New"_s));
    setPrompt("case \"$1\" in Username*) echo someone ;; Password*) echo s3cret ;; esac\n");
    const QString configuration = repository.git({u"config"_s, u"--list"_s});
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_COMPARE(app.subjects().value(0), u"New"_s);
    QCOMPARE(repository.git({u"config"_s, u"--list"_s}), configuration);
}

void TestFetch::cancelledPromptFailsCleanly_data()
{
    QTest::addColumn<bool>("https");
    QTest::newRow("https") << true;
    QTest::newRow("ssh") << false;
}

void TestFetch::cancelledPromptFailsCleanly()
{
    QFETCH(const bool, https);
    const TestRepository repository = Fixtures::linear();
    const QString path = addRemote(repository, u"origin"_s, u"New"_s);
    if (https) {
        useHttps(repository, u"origin"_s, path);
    } else {
        useSsh(repository, u"origin"_s, path, "\"$SSH_ASKPASS\" 'Password: ' || { echo 'Permission denied' >&2; exit 255; }\n" + connectToRemote);
    }
    setPrompt("exit 1\n");
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(https ? u"could not read Username"_s : u"Permission denied"_s), qPrintable(failure(app)));
    QTRY_VERIFY(!app.shows(u"transferDialog"_s));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(canFetch(app));
}

void TestFetch::prefersKdePrompt()
{
    const TestRepository repository = Fixtures::linear();
    useHttps(repository, u"origin"_s, addRemote(repository, u"origin"_s, u"New"_s));
    const QString prompt = script(u"ksshaskpass"_s, "case \"$1\" in Username*) echo someone ;; Password*) echo s3cret ;; esac\n");
    const QByteArray path = qgetenv("PATH");
    const auto restorePath = qScopeGuard([path] {
        qputenv("PATH", path);
    });
    qputenv("PATH", QByteArray(QFileInfo(prompt).path().toLocal8Bit() + ':' + path));
    qunsetenv("SSH_ASKPASS");
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_COMPARE(app.subjects().value(0), u"New"_s);
}

void TestFetch::hidesCredentialsInOutput_data()
{
    QTest::addColumn<QString>("printed");
    QTest::addColumn<QString>("shown");
    QTest::newRow("password") << u"at https://bob:hunter2@host.invalid/x now"_s << u"at https://***@host.invalid/x now"_s;
    QTest::newRow("token as the user name") << u"'https://hunter2@host.invalid/x'"_s << u"'https://***@host.invalid/x'"_s;
    QTest::newRow("unescaped symbols") << u"https://bob:a/hunter2@#hunter2@host.invalid/x"_s << u"https://***@host.invalid/x"_s;
    QTest::newRow("ssh") << u"ssh://bob:hunter2@host.invalid/x"_s << u"ssh://bob:***@host.invalid/x"_s;
    QTest::newRow("without a scheme") << u"bob:hunter2@host.invalid: denied"_s << u"bob:***@host.invalid: denied"_s;
    QTest::newRow("no credentials") << u"git@host.invalid:x and https://host.invalid:80/a@b"_s << u"git@host.invalid:x and https://host.invalid:80/a@b"_s;
}

void TestFetch::hidesCredentialsInOutput()
{
    QFETCH(const QString, printed);
    QFETCH(const QString, shown);
    const TestRepository repository = Fixtures::linear();
    const QString path = addRemote(repository, u"origin"_s, u"New"_s);
    const QString marker = newTemporaryDirectory() + u"/continue"_s;
    // Printed in two pieces, as slow output can be.
    const QByteArray text = printed.toUtf8();
    const QByteArray half = QByteArray::number(text.size() / 2);
    useSsh(repository,
           u"origin"_s,
           path,
           "text=\"" + text + "\"\nprintf '%s' \"$text\" | head -c " + half + " >&2\nsleep 0.2\nprintf '%s\\n' \"$text\" | tail -c +$((" + half
               + " + 1)) >&2\nfor i in $(seq 600); do [ -e " + marker.toLocal8Bit() + " ] && break; sleep 0.05; done\nexit 1\n");
    AppDriver app({repository.path()});
    waitForHistory(app, 3);

    quickFetch(app);

    QTRY_VERIFY2(progress(app).contains(shown), qPrintable(progress(app)));
    QVERIFY(!progress(app).contains(u"hunter2"_s));
    QVERIFY(QFile(marker).open(QIODevice::WriteOnly));
    QTRY_VERIFY2(failure(app).contains(shown), qPrintable(failure(app)));
    QVERIFY(!failure(app).contains(u"hunter2"_s));
}

APP_TEST_MAIN(TestFetch)
#include "test_fetch.moc"
