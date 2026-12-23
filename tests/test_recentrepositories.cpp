#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QListWidget>
#include <QToolButton>

using namespace Qt::StringLiterals;

namespace
{
TestRepository repositoryCalled(const QString &name)
{
    TestRepository repository(name);
    repository.commit(u"Work on "_s + name);
    return repository;
}

/// The rows of the start view's list, or nothing when it isn't shown.
QStringList recentRepositories(const AppDriver &app)
{
    QStringList rows;
    if (const auto *list = app.find<QListWidget>(u"recentRepositories"_s)) {
        for (int row = 0; row < list->count(); ++row) {
            rows << list->item(row)->text();
        }
    }
    return rows;
}

/// The message banner's button that removes a repository from the list; null when it isn't offered.
QToolButton *removeButton(const AppDriver &app)
{
    const auto *banner = app.find(u"messageBanner"_s);
    const auto buttons = banner ? banner->findChildren<QToolButton *>() : QList<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (button->isVisible() && KLocalizedString::removeAcceleratorMarker(button->text()) == u"Remove from List"_s) {
            return button;
        }
    }
    return nullptr;
}

/// How the list shows a repository: its name above its path.
QString rowFor(const TestRepository &repository, const QString &name)
{
    return name + u'\n' + repository.path();
}
}

class TestRecentRepositories : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void closingReturnsToTheStartView();
    void openedRepositoriesAreListedMostRecentFirst();
    void listSurvivesARestart();
    void choosingARepositoryOpensIt_data();
    void choosingARepositoryOpensIt();
    void lastRepositoryReopensAtStartup();
    void closedRepositoryStaysClosedAfterARestart();
    void commandLinePathWinsOverTheLastRepository();
    void missingRepositoryCanBeRemovedFromTheList_data();
    void missingRepositoryCanBeRemovedFromTheList();
    void missingLastRepositoryIsReportedAtStartup();
    void removalIsOfferedOnlyWithItsMessage();
};

void TestRecentRepositories::closingReturnsToTheStartView()
{
    const TestRepository repository = repositoryCalled(u"alpha"_s);
    AppDriver app;
    const QString titleWithoutRepository = app.title();
    QVERIFY(!app.menuItem(u"Repository"_s, u"Close Repository"_s)->isEnabled());
    app.openWithPicker(repository.path());
    QTRY_COMPARE(app.subjects(), QStringList({u"Work on alpha"_s}));

    app.press(Qt::CTRL | Qt::Key_W);

    QVERIFY(app.shows(u"startPage"_s));
    QVERIFY(!app.shows(u"revisionGrid"_s));
    QCOMPARE(app.title(), titleWithoutRepository);
    QVERIFY(!app.menuItem(u"Repository"_s, u"Close Repository"_s)->isEnabled());
    QVERIFY(!app.menuItem(u"Repository"_s, u"Refresh"_s)->isEnabled());
}

void TestRecentRepositories::openedRepositoriesAreListedMostRecentFirst()
{
    const TestRepository alpha = repositoryCalled(u"alpha"_s);
    const TestRepository beta = repositoryCalled(u"beta"_s);
    const QString link = newTemporaryDirectory() + u"/link"_s;
    QVERIFY(QFile::link(alpha.path(), link));
    AppDriver app({alpha.path()});
    QTRY_COMPARE(app.title(), u"alpha (main)"_s);
    app.openWithPicker(beta.path());
    QTRY_COMPARE(app.title(), u"beta (main)"_s);
    app.press(Qt::CTRL | Qt::Key_W);
    QCOMPARE(recentRepositories(app), QStringList({rowFor(beta, u"beta"_s), rowFor(alpha, u"alpha"_s)}));

    // Another way to the same repository must not add a second row.
    app.openWithPicker(link);
    QTRY_COMPARE(app.title(), u"alpha (main)"_s);
    app.press(Qt::CTRL | Qt::Key_W);

    QCOMPARE(recentRepositories(app), QStringList({rowFor(alpha, u"alpha"_s), rowFor(beta, u"beta"_s)}));
}

void TestRecentRepositories::listSurvivesARestart()
{
    // A comma and a dollar sign are special in KDE configuration files.
    const TestRepository alpha = repositoryCalled(u"al,pha $HOME"_s);
    const TestRepository beta = repositoryCalled(u"beta"_s);
    {
        AppDriver app({alpha.path()});
        QTRY_COMPARE(app.title(), u"al,pha $HOME (main)"_s);
        app.openWithPicker(beta.path());
        QTRY_COMPARE(app.title(), u"beta (main)"_s);
        app.press(Qt::CTRL | Qt::Key_W);
    }

    AppDriver app;

    QCOMPARE(recentRepositories(app), QStringList({rowFor(beta, u"beta"_s), rowFor(alpha, u"al,pha $HOME"_s)}));
}

void TestRecentRepositories::choosingARepositoryOpensIt_data()
{
    QTest::addColumn<bool>("withMouse");
    QTest::newRow("keyboard") << false;
    QTest::newRow("mouse") << true;
}

void TestRecentRepositories::choosingARepositoryOpensIt()
{
    QFETCH(bool, withMouse);
    const TestRepository alpha = repositoryCalled(u"alpha"_s);
    const TestRepository beta = repositoryCalled(u"beta"_s);
    AppDriver app({alpha.path()});
    QTRY_COMPARE(app.title(), u"alpha (main)"_s);
    app.openWithPicker(beta.path());
    QTRY_COMPARE(app.subjects(), QStringList({u"Work on beta"_s}));
    app.press(Qt::CTRL | Qt::Key_W);

    if (withMouse) {
        const auto *list = app.find<QListWidget>(u"recentRepositories"_s);
        QVERIFY(list);
        const QPoint position = list->visualItemRect(list->item(1)).center();
        QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, position);
        QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, position);
    } else {
        app.press(Qt::Key_Down);
        app.press(Qt::Key_Return);
    }

    QTRY_COMPARE(app.subjects(), QStringList({u"Work on alpha"_s}));
    QCOMPARE(app.title(), u"alpha (main)"_s);
    QVERIFY(!app.shows(u"startPage"_s));
}

void TestRecentRepositories::lastRepositoryReopensAtStartup()
{
    const TestRepository alpha = repositoryCalled(u"alpha"_s);
    const TestRepository beta = repositoryCalled(u"beta"_s);
    {
        AppDriver app({alpha.path()});
        QTRY_COMPARE(app.title(), u"alpha (main)"_s);
        app.openWithPicker(beta.path());
        QTRY_COMPARE(app.title(), u"beta (main)"_s);
    }

    AppDriver app;

    QTRY_COMPARE(app.subjects(), QStringList({u"Work on beta"_s}));
    QCOMPARE(app.title(), u"beta (main)"_s);
}

void TestRecentRepositories::closedRepositoryStaysClosedAfterARestart()
{
    const TestRepository repository = repositoryCalled(u"alpha"_s);
    {
        AppDriver app({repository.path()});
        QTRY_COMPARE(app.title(), u"alpha (main)"_s);
        app.press(Qt::CTRL | Qt::Key_W);
    }

    AppDriver app;
    QStringList titles;
    connect(app.window(), &QWidget::windowTitleChanged, this, [&titles](const QString &title) {
        titles << title;
    });

    // Opening another gives the first the chance to appear, if it was being opened.
    const TestRepository other = repositoryCalled(u"beta"_s);
    QVERIFY(app.shows(u"startPage"_s));
    app.openWithPicker(other.path());
    QTRY_COMPARE(app.title(), u"beta (main)"_s);
    QVERIFY(titles.filter(u"alpha"_s).isEmpty());
}

void TestRecentRepositories::commandLinePathWinsOverTheLastRepository()
{
    const TestRepository alpha = repositoryCalled(u"alpha"_s);
    const TestRepository beta = repositoryCalled(u"beta"_s);
    {
        AppDriver app({alpha.path()});
        QTRY_COMPARE(app.title(), u"alpha (main)"_s);
    }

    AppDriver app({beta.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"Work on beta"_s}));
    QCOMPARE(app.title(), u"beta (main)"_s);
}

void TestRecentRepositories::missingRepositoryCanBeRemovedFromTheList_data()
{
    QTest::addColumn<QString>("deleted");
    QTest::addColumn<bool>("insideAnother");
    QTest::newRow("folder deleted") << u"."_s << false;
    QTest::newRow("no longer a repository") << u".git"_s << false;
    // Git would find the outer repository, but that isn't the one the user chose.
    QTest::newRow("no longer a repository, inside another") << u".git"_s << true;
}

void TestRecentRepositories::missingRepositoryCanBeRemovedFromTheList()
{
    QFETCH(QString, deleted);
    QFETCH(bool, insideAnother);
    const TestRepository gone = repositoryCalled(u"gone"_s);
    const TestRepository kept = repositoryCalled(u"kept"_s);
    if (insideAnother) {
        gone.git({u"init"_s, u"--quiet"_s, u".."_s});
    }
    AppDriver app({kept.path()});
    QTRY_COMPARE(app.title(), u"kept (main)"_s);
    app.openWithPicker(gone.path());
    QTRY_COMPARE(app.title(), u"gone (main)"_s);
    app.press(Qt::CTRL | Qt::Key_W);
    QVERIFY(QDir(QDir::cleanPath(gone.path(deleted))).removeRecursively());

    app.press(Qt::Key_Return);

    QTRY_VERIFY(app.message().contains(gone.path()));
    QVERIFY(app.shows(u"startPage"_s));
    // It is only an offer: nothing goes until the user accepts.
    QCOMPARE(recentRepositories(app), QStringList({rowFor(gone, u"gone"_s), rowFor(kept, u"kept"_s)}));
    QVERIFY(removeButton(app));
    QTest::mouseClick(removeButton(app), Qt::LeftButton);

    QCOMPARE(recentRepositories(app), QStringList({rowFor(kept, u"kept"_s)}));
    QCOMPARE(app.message(), QString());
}

void TestRecentRepositories::missingLastRepositoryIsReportedAtStartup()
{
    const TestRepository gone = repositoryCalled(u"gone"_s);
    {
        AppDriver app({gone.path()});
        QTRY_COMPARE(app.title(), u"gone (main)"_s);
    }
    QVERIFY(QDir(gone.path()).removeRecursively());
    {
        AppDriver app;
        QTRY_VERIFY(app.message().contains(gone.path()));
        QCOMPARE(recentRepositories(app), QStringList({rowFor(gone, u"gone"_s)}));
        QVERIFY(removeButton(app));
        QTest::mouseClick(removeButton(app), Qt::LeftButton);
        QVERIFY(!app.shows(u"recentRepositories"_s));
    }

    // Once removed, it isn't mentioned again.
    AppDriver app;

    QVERIFY(app.shows(u"startPage"_s));
    QVERIFY(!app.shows(u"recentRepositories"_s));
    QCOMPARE(app.message(), QString());
}

void TestRecentRepositories::removalIsOfferedOnlyWithItsMessage()
{
    const TestRepository gone = repositoryCalled(u"gone"_s);
    const QString plainFolder = newTemporaryDirectory();
    AppDriver app({gone.path()});
    QTRY_COMPARE(app.title(), u"gone (main)"_s);
    app.press(Qt::CTRL | Qt::Key_W);
    QVERIFY(QDir(gone.path()).removeRecursively());
    app.press(Qt::Key_Return);
    QTRY_VERIFY(removeButton(app));

    app.openWithPicker(plainFolder);

    QTRY_VERIFY(app.message().contains(plainFolder));
    QVERIFY(!removeButton(app));
}

APP_TEST_MAIN(TestRecentRepositories)
#include "test_recentrepositories.moc"
