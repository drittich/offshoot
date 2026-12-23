#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>

using namespace Qt::StringLiterals;

class TestPull : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void quickPullFastForwards();
    void quickPullMergesDivergedBranch();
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

APP_TEST_MAIN(TestPull)
#include "test_pull.moc"
