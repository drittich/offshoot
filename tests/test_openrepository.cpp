#include "app/appinfo.h"
#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QScopeGuard>

using namespace Qt::StringLiterals;

namespace
{
const QStringList threeCommits{u"Commit 3"_s, u"Commit 2"_s, u"Commit 1"_s};
}

class TestOpenRepository : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void commandLinePathShowsCommits();
    void withoutAPathShowsTheStartPage();
    void folderPickerOpensRepository();
    void relativePathIsResolved();
    void subfolderOpensContainingRepository_data();
    void subfolderOpensContainingRepository();
    void bareRepositoryOpens();
    void otherFoldersAreRefused_data();
    void otherFoldersAreRefused();
    void messageGoesAwayOnceARepositoryOpens();
    void commitsOfEveryBranchAreShown();
    void linkedWorktreeShowsItsOwnBranch();
    void detachedHeadIsShownInTheTitle();
    void commitsOnlyOnDetachedHeadAreShown();
    void emptyRepositoryExplainsItself();
    void refreshPicksUpOutsideChanges();
    void refreshPicksUpFirstCommit();
    void refreshReportsARepositoryThatIsGone();
    void supersededOpenIsDiscarded();
    void historyStillLoadingIsDiscarded();
    void userConfigurationDoesNotDisturbHistory();
    void inheritedGitDirIsIgnored();
};

void TestOpenRepository::commandLinePathShowsCommits()
{
    TestRepository repository;
    repository.commit(u"Add a file"_s);
    repository.commit(u"Überarbeite «alles» 日本"_s, u"Zoë Ångström <zoe@example.com>"_s);

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"Überarbeite «alles» 日本"_s, u"Add a file"_s}));
    QCOMPARE(app.gridColumn(u"Author"_s), QStringList({u"Zoë Ångström"_s, u"Test User"_s}));
    QCOMPARE(app.gridColumn(u"SHA"_s), QStringList({repository.id(u"HEAD"_s).first(7), repository.id(u"HEAD~1"_s).first(7)}));
    app.menuItem(u"View"_s, u"Show Relative Dates"_s)->trigger();
    const QStringList dates = app.gridColumn(u"Date"_s);
    QVERIFY2(dates[0].contains(u"12:01"_s) && dates[0].contains(u"2024"_s), qPrintable(dates[0]));
    QVERIFY2(dates[1].contains(u"12:00"_s), qPrintable(dates[1]));
    QCOMPARE(app.title(), u"project (main)"_s);
}

void TestOpenRepository::withoutAPathShowsTheStartPage()
{
    AppDriver app;

    QVERIFY(app.shows(u"startPage"_s));
    QCOMPARE(app.title(), QString::fromLatin1(AppInfo::displayName));
    QVERIFY(app.menuItem(u"Repository"_s, u"Open Repository…"_s)->isEnabled());
    QVERIFY(!app.menuItem(u"Repository"_s, u"Refresh"_s)->isEnabled());
}

void TestOpenRepository::folderPickerOpensRepository()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app;

    app.openWithPicker(repository.path());

    QTRY_COMPARE(app.subjects(), threeCommits);
    QVERIFY(!app.shows(u"startPage"_s));
    QVERIFY(app.menuItem(u"Repository"_s, u"Refresh"_s)->isEnabled());
}

void TestOpenRepository::relativePathIsResolved()
{
    const TestRepository repository = Fixtures::linear();
    const QString previous = QDir::currentPath();
    QDir::setCurrent(repository.path());
    AppDriver app({u"."_s});
    QDir::setCurrent(previous);

    QTRY_COMPARE(app.title(), u"project (main)"_s);
}

void TestOpenRepository::subfolderOpensContainingRepository_data()
{
    QTest::addColumn<QString>("folder");
    QTest::newRow("tracked folder") << u"src/deep"_s;
    QTest::newRow("Git's own folder") << u".git"_s;
    QTest::newRow("inside Git's own folder") << u".git/refs"_s;
}

void TestOpenRepository::subfolderOpensContainingRepository()
{
    QFETCH(QString, folder);
    TestRepository repository;
    repository.write(u"src/deep/file.txt"_s, "text\n");
    repository.commit(u"Add a deep file"_s);

    AppDriver app({repository.path(folder)});

    QTRY_COMPARE(app.subjects(), QStringList({u"Add a deep file"_s}));
    QCOMPARE(app.title(), u"project (main)"_s);
}

void TestOpenRepository::bareRepositoryOpens()
{
    const TestRepository repository = Fixtures::linear();
    const QString bare = newTemporaryDirectory() + u"/server.git"_s;
    repository.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, bare});

    AppDriver app({bare});

    QTRY_COMPARE(app.subjects(), threeCommits);
    QCOMPARE(app.title(), u"server.git (main)"_s);
}

void TestOpenRepository::otherFoldersAreRefused_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("reason");
    QTest::newRow("not a repository") << u"plain"_s << u"could not be opened as a Git repository"_s;
    QTest::newRow("missing") << u"missing"_s << u"there is no such folder"_s;
}

void TestOpenRepository::otherFoldersAreRefused()
{
    QFETCH(QString, name);
    QFETCH(QString, reason);
    const QString directory = newTemporaryDirectory();
    QVERIFY(QDir(directory).mkdir(u"plain"_s));
    const QString path = directory + u'/' + name;
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects(), threeCommits);

    app.window()->openRepository(path);

    QTRY_VERIFY(!app.message().isEmpty());
    QVERIFY2(app.message().contains(path) && app.message().contains(reason), qPrintable(app.message()));
    QCOMPARE(app.subjects(), threeCommits);
    QCOMPARE(app.title(), u"project (main)"_s);
}

void TestOpenRepository::messageGoesAwayOnceARepositoryOpens()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({newTemporaryDirectory()});
    QTRY_VERIFY(!app.message().isEmpty());
    QVERIFY(app.shows(u"startPage"_s));

    app.openWithPicker(repository.path());

    QTRY_COMPARE(app.subjects(), threeCommits);
    QCOMPARE(app.message(), QString());
}

void TestOpenRepository::commitsOfEveryBranchAreShown()
{
    TestRepository repository = Fixtures::merged();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"unmerged"_s, u"HEAD~1"_s});
    repository.commit(u"Unmerged work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects().size(), 5);
    QStringList subjects = app.subjects();
    QCOMPARE(subjects.last(), u"Base"_s);
    subjects.sort();
    QCOMPARE(subjects, QStringList({u"Base"_s, u"Feature work"_s, u"Main work"_s, u"Merge feature"_s, u"Unmerged work"_s}));
}

void TestOpenRepository::linkedWorktreeShowsItsOwnBranch()
{
    const auto repositories = Fixtures::linkedWorktree();

    AppDriver app({repositories.linked.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"Side work"_s}) + threeCommits);
    QCOMPARE(app.title(), u"linked (side)"_s);
}

void TestOpenRepository::detachedHeadIsShownInTheTitle()
{
    const TestRepository repository = Fixtures::detachedHead();

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), threeCommits);
    QCOMPARE(app.title(), u"project (detached HEAD at %1)"_s.arg(repository.id().first(7)));
}

void TestOpenRepository::commitsOnlyOnDetachedHeadAreShown()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
    repository.commit(u"On no branch"_s);

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"On no branch"_s}) + threeCommits);
}

void TestOpenRepository::emptyRepositoryExplainsItself()
{
    const TestRepository repository = Fixtures::empty();

    AppDriver app({repository.path()});

    QTRY_VERIFY(app.shows(u"emptyRepositoryMessage"_s));
    QCOMPARE(app.title(), u"project (main)"_s);
    QCOMPARE(app.message(), QString());
}

void TestOpenRepository::refreshPicksUpOutsideChanges()
{
    TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects(), threeCommits);

    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic/new"_s});
    repository.commit(u"Made elsewhere"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects(), QStringList({u"Made elsewhere"_s}) + threeCommits);
    QCOMPARE(app.title(), u"project (topic/new)"_s);
}

void TestOpenRepository::refreshPicksUpFirstCommit()
{
    TestRepository repository = Fixtures::empty();
    AppDriver app({repository.path()});
    QTRY_VERIFY(app.shows(u"emptyRepositoryMessage"_s));

    repository.commit(u"First"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects(), QStringList({u"First"_s}));
    QVERIFY(!app.shows(u"emptyRepositoryMessage"_s));
}

void TestOpenRepository::refreshReportsARepositoryThatIsGone()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects(), threeCommits);

    QVERIFY(QDir(repository.path()).removeRecursively());
    app.press(Qt::Key_F5);

    QTRY_VERIFY(app.message().contains(u"could not be read"_s));
    QCOMPARE(app.subjects(), threeCommits);
}

void TestOpenRepository::supersededOpenIsDiscarded()
{
    const TestRepository first = Fixtures::linear();
    TestRepository second(u"second"_s);
    second.commit(u"Only commit"_s);
    AppDriver app;

    // No events are processed in between, so the first is still being opened when the second is chosen.
    app.openWithPicker(first.path());
    app.openWithPicker(second.path());

    QStringList titles;
    connect(app.window(), &QWidget::windowTitleChanged, this, [&titles](const QString &title) {
        titles << title;
    });
    QTRY_COMPARE(app.subjects(), QStringList({u"Only commit"_s}));
    QVERIFY2(titles.filter(u"project"_s).isEmpty(), "The superseded repository was shown");
}

void TestOpenRepository::historyStillLoadingIsDiscarded()
{
    // Large enough that its history arrives in many pieces.
    const TestRepository large;
    QByteArray stream;
    for (int number = 1; number <= 20000; ++number) {
        stream += "commit refs/heads/main\ncommitter Test User <test@example.com> " + QByteArray::number(1700000000 + number)
            + " +0000\ndata 5\nLarge\n\n";
    }
    large.write(u"stream"_s, stream);
    large.git({u"-c"_s, u"alias.import=!git fast-import --quiet <stream"_s, u"import"_s});
    TestRepository small(u"small"_s);
    small.commit(u"Only commit"_s);

    AppDriver app({large.path()});
    // Stop at the first piece. QTRY_VERIFY, or processEvents with a deadline, would go on for longer.
    const QDeadlineTimer deadline(5000);
    while (app.subjects().isEmpty() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
    }
    QVERIFY(!app.subjects().isEmpty());
    QVERIFY2(app.subjects().size() < 20000, "The history finished loading before it could be superseded");
    app.openWithPicker(small.path());

    QTRY_COMPARE(app.subjects(), QStringList({u"Only commit"_s}));
    // Reading the small repository again gives leftovers from the large one the chance to show up.
    small.commit(u"Another"_s);
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.subjects(), QStringList({u"Another"_s, u"Only commit"_s}));
}

void TestOpenRepository::userConfigurationDoesNotDisturbHistory()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"config"_s, u"log.showSignature"_s, u"true"_s});
    repository.git({u"config"_s, u"color.ui"_s, u"always"_s});
    repository.git({u"config"_s, u"i18n.logOutputEncoding"_s, u"UTF-16"_s});
    repository.git({u"config"_s, u"log.date"_s, u"relative"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), threeCommits);
}

void TestOpenRepository::inheritedGitDirIsIgnored()
{
    const TestRepository repository = Fixtures::linear();
    TestRepository other(u"other"_s);
    other.commit(u"Unrelated"_s);
    qputenv("GIT_DIR", QFile::encodeName(other.path(u".git"_s)));

    AppDriver app({repository.path()});
    const auto restore = qScopeGuard([] {
        qunsetenv("GIT_DIR");
    });

    QTRY_COMPARE(app.subjects(), threeCommits);
}

APP_TEST_MAIN(TestOpenRepository)
#include "test_openrepository.moc"
