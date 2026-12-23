#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAction>
#include <QApplication>
#include <QLabel>

using namespace Qt::StringLiterals;

namespace
{
/// Newest first: Fix login, Add report (by Ada), Fix logout, Write manual.
TestRepository mixed()
{
    TestRepository repository;
    repository.commit(u"Write manual"_s);
    repository.commit(u"Fix logout"_s);
    repository.commit(u"Add report"_s, u"Ada Lovelace <ada@example.com>"_s);
    repository.commit(u"Fix login"_s);
    return repository;
}

void type(const QString &text)
{
    QTest::keyClicks(QApplication::focusWidget(), text);
}

QString searchText(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"quickSearch"_s);
    return label ? label->text() : QString();
}
}

class TestQuickSearch : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void typingFindsSubjects();
    void typingFindsAuthors();
    void nextAndPreviousMatch();
    void saysWhenNothingMatches();
    void escapeAndBackspaceEditTheSearch();
    void aPauseStartsANewSearch();
    void uncommittedWorkIsNotSearched();
    void nextNeedsASearch();
};

void TestQuickSearch::typingFindsSubjects()
{
    const TestRepository repository = mixed();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s}));

    type(u"fix lo"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s})); // Still a match.
    QVERIFY2(searchText(app).contains(u"fix lo"_s), qPrintable(searchText(app)));
    type(u"gout"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Fix logout"_s}));
}

void TestQuickSearch::typingFindsAuthors()
{
    const TestRepository repository = mixed();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s}));

    type(u"LOVE"_s);

    QCOMPARE(app.selectedSubjects(), QStringList({u"Add report"_s}));
}

void TestQuickSearch::nextAndPreviousMatch()
{
    const TestRepository repository = mixed();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s}));
    type(u"fix"_s);

    app.press(Qt::ALT | Qt::Key_Down);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Fix logout"_s}));
    app.press(Qt::ALT | Qt::Key_Down);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s})); // Round to the top.
    app.press(Qt::ALT | Qt::Key_Up);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Fix logout"_s}));
    app.press(Qt::ALT | Qt::Key_Up);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s}));
}

void TestQuickSearch::saysWhenNothingMatches()
{
    const TestRepository repository = mixed();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s}));
    app.clickCommit(u"Add report"_s);

    type(u"zebra"_s);

    QVERIFY2(searchText(app).contains(u"No match"_s) && searchText(app).contains(u"zebra"_s), qPrintable(searchText(app)));
    QCOMPARE(app.selectedSubjects(), QStringList({u"Add report"_s}));
}

void TestQuickSearch::escapeAndBackspaceEditTheSearch()
{
    const TestRepository repository = mixed();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s}));

    type(u"manuel"_s);
    app.press(Qt::Key_Backspace);
    app.press(Qt::Key_Backspace);
    type(u"al"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Write manual"_s}));
    QVERIFY(!searchText(app).contains(u"No match"_s));

    app.press(Qt::Key_Escape);
    QVERIFY(!app.shows(u"quickSearch"_s));
    type(u"report"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Add report"_s}));
}

void TestQuickSearch::aPauseStartsANewSearch()
{
    const TestRepository repository = mixed();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s}));
    type(u"logout"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Fix logout"_s}));

    QTRY_VERIFY(!app.shows(u"quickSearch"_s));

    app.press(Qt::ALT | Qt::Key_Down); // The last search still works.
    QVERIFY(searchText(app).contains(u"logout"_s));
    QTRY_VERIFY(!app.shows(u"quickSearch"_s));
    type(u"report"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Add report"_s}));
}

void TestQuickSearch::uncommittedWorkIsNotSearched()
{
    TestRepository repository;
    repository.commit(u"Work on parser"_s);
    repository.commit(u"Other"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Other"_s}));
    app.clickCommit(u"Working directory"_s);

    type(u"work"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Work on parser"_s}));

    app.clickCommit(u"Working directory"_s);
    app.press(Qt::ALT | Qt::Key_Up);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Work on parser"_s}));
}

void TestQuickSearch::nextNeedsASearch()
{
    const TestRepository repository = mixed();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Fix login"_s}));
    const QAction *next = app.menuItem(u"Navigate"_s, u"Next Match"_s);
    QVERIFY(next && app.menuItem(u"Navigate"_s, u"Previous Match"_s));
    QVERIFY(!next->isEnabled());

    type(u"fix"_s);

    QVERIFY(next->isEnabled());
}

APP_TEST_MAIN(TestQuickSearch)
#include "test_quicksearch.moc"
