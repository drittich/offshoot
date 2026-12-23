#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTreeWidget>

using namespace Qt::StringLiterals;

class TestRemotes : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void addsRemote();
    void addsRemoteWithPushAddress();
    void explainsBadSettings_data();
    void explainsBadSettings();
    void renames();
    void changesAddresses();
    void editingKeepsOtherAddresses();
    void removes();
    void cancelIsDefaultWhenRemoving_data();
    void cancelIsDefaultWhenRemoving();
    void hidesStoredPassword();
    void failureHidesPassword();
    void needsOpenRepository();
};

namespace
{
/// Adds a bare repository as a remote, with main and topic pushed and main following it.
void addRemote(const TestRepository &repository, const QString &name)
{
    const QString path = newTemporaryDirectory() + u"/remote.git"_s;
    repository.git({u"init"_s, u"--quiet"_s, u"--bare"_s, path});
    repository.git({u"remote"_s, u"add"_s, name, path});
    repository.git({u"push"_s, u"--quiet"_s, u"--set-upstream"_s, name, u"main"_s, u"main:topic"_s});
}

QString config(const TestRepository &repository, const QString &key)
{
    return repository.git({u"config"_s, u"--default"_s, u"none"_s, u"--get"_s, key});
}

QString allConfig(const TestRepository &repository)
{
    return repository.git({u"config"_s, u"--local"_s, u"--list"_s});
}

QStringList remotes(const TestRepository &repository)
{
    return repository.git({u"remote"_s}).split(u'\n', Qt::SkipEmptyParts);
}

/// The dialog's rows: "name address".
QStringList rows(const AppDriver &app)
{
    QStringList rows;
    if (const auto *list = app.find<QTreeWidget>(u"remotesList"_s)) {
        for (int row = 0; row < list->topLevelItemCount(); ++row) {
            rows << list->topLevelItem(row)->text(0) + u' ' + list->topLevelItem(row)->text(1);
        }
    }
    return rows;
}

void openRemotes(const AppDriver &app, int count)
{
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.menuItem(u"Repository"_s, u"Manage Remotes…"_s)->trigger();
    QTRY_VERIFY(app.shows(u"remotesDialog"_s));
    QTRY_COMPARE(rows(app).size(), count);
}

void click(const AppDriver &app, const QString &button)
{
    const auto isEnabled = [&] {
        const auto *found = app.find<QPushButton>(button);
        return found && found->isEnabled();
    };
    QTRY_VERIFY2(isEnabled(), qPrintable(button));
    app.find<QPushButton>(button)->click();
}

void enter(const AppDriver &app, const QString &field, const QString &text)
{
    auto *edit = app.find<QLineEdit>(field);
    QVERIFY2(edit, qPrintable(field));
    edit->setText(text);
}

QString confirmation(const AppDriver &app)
{
    const auto *box = app.find<QMessageBox>(u"confirmation"_s);
    return box ? box->text() + u'\n' + box->informativeText() : QString();
}
}

void TestRemotes::addsRemote()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openRemotes(app, 0);
    QVERIFY(!app.find<QPushButton>(u"editRemote"_s)->isEnabled());
    QVERIFY(!app.find<QPushButton>(u"removeRemote"_s)->isEnabled());

    click(app, u"addRemote"_s);
    enter(app, u"remoteName"_s, u"origin"_s);
    enter(app, u"remoteUrl"_s, u" /srv/project.git "_s);
    click(app, u"acceptButton"_s);

    QTRY_COMPARE(rows(app), QStringList{u"origin /srv/project.git"_s});
    QCOMPARE(remotes(repository), QStringList{u"origin"_s});
    QCOMPARE(config(repository, u"remote.origin.url"_s), u"/srv/project.git"_s);
    QCOMPARE(config(repository, u"remote.origin.pushurl"_s), u"none"_s);
    // Fetching becomes possible once the window knows about it.
    QTRY_VERIFY(app.menuItem(u"Commands"_s, u"Quick Fetch"_s)->isEnabled());
}

void TestRemotes::addsRemoteWithPushAddress()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openRemotes(app, 0);

    click(app, u"addRemote"_s);
    enter(app, u"remoteName"_s, u"my.fork/one"_s);
    enter(app, u"remoteUrl"_s, u"https://host.invalid/x"_s);
    enter(app, u"remotePushUrl"_s, u"git@host.invalid:x"_s);
    click(app, u"acceptButton"_s);

    QTRY_COMPARE(rows(app), QStringList{u"my.fork/one https://host.invalid/x (push: git@host.invalid:x)"_s});
    QCOMPARE(config(repository, u"remote.my.fork/one.url"_s), u"https://host.invalid/x"_s);
    QCOMPARE(config(repository, u"remote.my.fork/one.pushurl"_s), u"git@host.invalid:x"_s);
}

void TestRemotes::explainsBadSettings_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("url");
    QTest::addColumn<QString>("explanation");
    QTest::newRow("existing name") << u"origin"_s << u"/x"_s << u"already a remote called “origin”"_s;
    QTest::newRow("below an existing name") << u"origin/x"_s << u"/x"_s << u"existing remote “origin”"_s;
    QTest::newRow("invalid name") << u"my remote"_s << u"/x"_s << u"spaces"_s;
    QTest::newRow("like an option") << u"-x"_s << u"/x"_s << u"“-”"_s;
    QTest::newRow("password") << u"new"_s << u"https://me:s3cret@host.invalid/x"_s << u"password"_s;
    QTest::newRow("no address") << u"new"_s << QString() << QString();
}

void TestRemotes::explainsBadSettings()
{
    QFETCH(const QString, name);
    QFETCH(const QString, url);
    QFETCH(const QString, explanation);
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    AppDriver app({repository.path()});
    openRemotes(app, 1);

    click(app, u"addRemote"_s);
    enter(app, u"remoteName"_s, name);
    enter(app, u"remoteUrl"_s, url);

    QVERIFY(!app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
    const QString shown = app.find<QLabel>(u"remoteProblem"_s)->text();
    QVERIFY2(shown.contains(explanation), qPrintable(shown));
    app.press(Qt::Key_Return);
    QVERIFY(app.shows(u"remoteDialog"_s));
    QCOMPARE(remotes(repository), QStringList{u"origin"_s});
}

void TestRemotes::renames()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    const QString url = config(repository, u"remote.origin.url"_s);
    AppDriver app({repository.path()});
    openRemotes(app, 1);

    click(app, u"editRemote"_s);
    QCOMPARE(app.find<QLineEdit>(u"remoteName"_s)->text(), u"origin"_s);
    QCOMPARE(app.find<QLineEdit>(u"remoteUrl"_s)->text(), url);
    enter(app, u"remoteName"_s, u"upstream"_s);
    click(app, u"acceptButton"_s);

    QTRY_COMPARE(rows(app), QStringList{u"upstream "_s + url});
    QCOMPARE(remotes(repository), QStringList{u"upstream"_s});
    QCOMPARE(repository.id(u"refs/remotes/upstream/topic"_s), repository.id());
    QCOMPARE(config(repository, u"branch.main.remote"_s), u"upstream"_s);
}

void TestRemotes::changesAddresses()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    repository.git({u"config"_s, u"remote.origin.pushurl"_s, u"/old/push"_s});
    AppDriver app({repository.path()});
    openRemotes(app, 1);

    click(app, u"editRemote"_s);
    QCOMPARE(app.find<QLineEdit>(u"remotePushUrl"_s)->text(), u"/old/push"_s);
    enter(app, u"remoteUrl"_s, u"/new"_s);
    enter(app, u"remotePushUrl"_s, QString());
    click(app, u"acceptButton"_s);

    QTRY_COMPARE(rows(app), QStringList{u"origin /new"_s});
    QCOMPARE(config(repository, u"remote.origin.url"_s), u"/new"_s);
    QCOMPARE(config(repository, u"remote.origin.pushurl"_s), u"none"_s);
}

void TestRemotes::editingKeepsOtherAddresses()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    for (const QString &key : {u"remote.origin.url"_s, u"remote.origin.pushurl"_s, u"remote.origin.pushurl"_s}) {
        repository.git({u"config"_s, u"--add"_s, key, u"/second"_s + QString::number(allConfig(repository).size())});
    }
    const QStringList urls = repository.git({u"config"_s, u"--get-all"_s, u"remote.origin.url"_s}).split(u'\n');
    const QStringList pushUrls = repository.git({u"config"_s, u"--get-all"_s, u"remote.origin.pushurl"_s}).split(u'\n');
    AppDriver app({repository.path()});
    openRemotes(app, 1);

    click(app, u"editRemote"_s);
    QVERIFY(app.find<QLabel>(u"remoteNote"_s)->text().contains(u"more addresses"_s));
    enter(app, u"remoteUrl"_s, u"/new"_s);
    enter(app, u"remotePushUrl"_s, QString());
    click(app, u"acceptButton"_s);

    QTRY_COMPARE(repository.git({u"config"_s, u"--get-all"_s, u"remote.origin.pushurl"_s}), pushUrls[1]);
    QCOMPARE(repository.git({u"config"_s, u"--get-all"_s, u"remote.origin.url"_s}).split(u'\n'), QStringList({u"/new"_s, urls[1]}));
}

void TestRemotes::removes()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"fork"_s);
    addRemote(repository, u"origin"_s);
    AppDriver app({repository.path()});
    openRemotes(app, 2);
    auto *list = app.find<QTreeWidget>(u"remotesList"_s);
    list->setCurrentItem(list->topLevelItem(1));

    click(app, u"removeRemote"_s);
    const QString text = confirmation(app);
    QVERIFY2(text.contains(u"Remove the remote “origin”?"_s), qPrintable(text));
    QVERIFY2(text.contains(config(repository, u"remote.origin.url"_s)), qPrintable(text));
    QVERIFY2(text.contains(u"upstream: main"_s), qPrintable(text));
    QVERIFY2(text.contains(u"• origin/main"_s) && text.contains(u"• origin/topic"_s) && !text.contains(u"fork"_s), qPrintable(text));
    click(app, u"confirmButton"_s);

    QTRY_COMPARE(rows(app).size(), 1);
    QCOMPARE(remotes(repository), QStringList{u"fork"_s});
    QCOMPARE(repository.git({u"for-each-ref"_s, u"refs/remotes/origin"_s}), QString());
}

void TestRemotes::cancelIsDefaultWhenRemoving_data()
{
    QTest::addColumn<int>("key");
    QTest::newRow("Enter") << int(Qt::Key_Return);
    QTest::newRow("Escape") << int(Qt::Key_Escape);
}

void TestRemotes::cancelIsDefaultWhenRemoving()
{
    QFETCH(const int, key);
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    const QString before = allConfig(repository) + repository.git({u"for-each-ref"_s});
    AppDriver app({repository.path()});
    openRemotes(app, 1);
    click(app, u"removeRemote"_s);
    QTRY_VERIFY(!confirmation(app).isEmpty());

    app.press(Qt::Key(key));

    QTRY_VERIFY(confirmation(app).isEmpty());
    // Had removing started, this would be disabled until it finished.
    QVERIFY(app.find<QPushButton>(u"removeRemote"_s)->isEnabled());
    QCOMPARE(allConfig(repository) + repository.git({u"for-each-ref"_s}), before);
}

void TestRemotes::hidesStoredPassword()
{
    const TestRepository repository = Fixtures::linear();
    const QString url = u"https://me:s3cret@host.invalid/x"_s;
    repository.git({u"remote"_s, u"add"_s, u"origin"_s, url});
    AppDriver app({repository.path()});
    openRemotes(app, 1);
    QCOMPARE(rows(app), QStringList{u"origin https://***@host.invalid/x"_s});

    click(app, u"editRemote"_s);
    QCOMPARE(app.find<QLineEdit>(u"remoteUrl"_s)->text(), u"https://me@host.invalid/x"_s);
    QVERIFY(app.find<QLabel>(u"remoteNote"_s)->text().contains(u"password"_s));
    enter(app, u"remoteName"_s, u"other"_s);
    click(app, u"acceptButton"_s);

    // The address wasn't changed, so its password must not get lost.
    QTRY_COMPARE(config(repository, u"remote.other.url"_s), url);
    QTRY_VERIFY(rows(app).value(0).startsWith(u"other "_s));
    click(app, u"removeRemote"_s);
    QTRY_VERIFY(!confirmation(app).isEmpty());
    QVERIFY(!confirmation(app).contains(u"s3cret"_s));
}

void TestRemotes::failureHidesPassword()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"remote"_s, u"add"_s, u"origin"_s, u"/x"_s});
    repository.git({u"config"_s, u"remote.origin.pushurl"_s, u"https://me:s3cret@host.invalid/x"_s});
    AppDriver app({repository.path()});
    openRemotes(app, 1);
    click(app, u"editRemote"_s);
    enter(app, u"remotePushUrl"_s, QString());
    repository.write(u".git/config.lock"_s, {});

    click(app, u"acceptButton"_s);

    QTRY_VERIFY(app.shows(u"failureOutput"_s));
    const QString output = app.find<QPlainTextEdit>(u"failureOutput"_s)->toPlainText();
    QVERIFY2(output.contains(u"https://***@host.invalid/x"_s) && !output.contains(u"s3cret"_s), qPrintable(output));
    QVERIFY(app.find<QLabel>(u"failureMessage"_s)->text().contains(repository.path(u".git/config.lock"_s)));
}

void TestRemotes::needsOpenRepository()
{
    AppDriver app;
    QVERIFY(!app.menuItem(u"Repository"_s, u"Manage Remotes…"_s)->isEnabled());
}

APP_TEST_MAIN(TestRemotes)
#include "test_remotes.moc"
