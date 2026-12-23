#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAction>
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QSet>

using namespace Qt::StringLiterals;

namespace
{
bool isEnabled(const AppDriver &app, const QString &item)
{
    const QAction *action = app.menuItem(u"Navigate"_s, item);
    return action && action->isEnabled();
}

/// Opens Go to Commit, types the text and presses Enter.
void goTo(const AppDriver &app, const QString &text)
{
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_G);
    auto *field = app.find<QLineEdit>(u"goToCommitText"_s);
    QVERIFY(field);
    field->clear();
    QTest::keyClicks(field, text);
    QTest::keyClick(field, Qt::Key_Return);
}

QString goToProblem(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"goToCommitProblem"_s);
    return label ? label->text() : QString();
}

/// Commit 1 to 3 on main, with the tag v1 on the first and the branch topic on the second.
TestRepository withRefs()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"tag"_s, u"--annotate"_s, u"--message"_s, u"First"_s, u"v1"_s, u"HEAD~2"_s});
    repository.git({u"branch"_s, u"topic"_s, u"HEAD~1"_s});
    repository.git({u"update-ref"_s, u"refs/remotes/origin/topic"_s, u"HEAD~1"_s});
    return repository;
}
}

class TestGridNavigation : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parentAndChild();
    void parentAndChildReachUncommittedWork();
    void firstAndLastParent();
    void parentLeftOutByAFilterIsExplained();
    void backAndForward();
    void selectingAfterGoingBackDropsTheWayForward();
    void backSkipsCommitsThatAreGone();
    void backWorksFromTheCommitTab();
    void backReturnsToUncommittedWork();
    void backReturnsFromAHiddenCommit();
    void currentCommit();
    void navigationNeedsARepository();
    void goToCommit_data();
    void goToCommit();
    void goToCommitExplainsWhenThereIsNoMatch_data();
    void goToCommitExplainsWhenThereIsNoMatch();
    void goToCommitExplainsAnAmbiguousSha();
    void goToCommitExplainsACommitThatNoBranchLeadsTo();
    void goToCommitWithAFilter();
};

void TestGridNavigation::parentAndChild()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));

    app.press(Qt::CTRL | Qt::Key_P);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
    app.press(Qt::CTRL | Qt::Key_P);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 1"_s}));
    QVERIFY(!isEnabled(app, u"Go to Parent"_s));
    app.press(Qt::CTRL | Qt::Key_P);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 1"_s}));

    app.press(Qt::CTRL | Qt::Key_N);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
}

void TestGridNavigation::parentAndChildReachUncommittedWork()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: no changes"_s, u"Commit index: no changes"_s}));
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));

    app.press(Qt::CTRL | Qt::Key_N);
    QCOMPARE(app.selectedWorkingRows(), QStringList({u"Commit index: no changes"_s}));
    app.press(Qt::CTRL | Qt::Key_N);
    QCOMPARE(app.selectedWorkingRows(), QStringList({u"Working directory: no changes"_s}));
    QVERIFY(!isEnabled(app, u"Go to Child"_s));

    app.press(Qt::CTRL | Qt::Key_P);
    QCOMPARE(app.selectedWorkingRows(), QStringList({u"Commit index: no changes"_s}));
    app.press(Qt::CTRL | Qt::Key_P);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
}

void TestGridNavigation::firstAndLastParent()
{
    const TestRepository repository = Fixtures::merged();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Merge feature"_s}));

    app.press(Qt::CTRL | Qt::Key_Right);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Feature work"_s}));
    app.press(Qt::CTRL | Qt::Key_N);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Merge feature"_s}));
    app.press(Qt::CTRL | Qt::Key_Left);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Main work"_s}));
}

void TestGridNavigation::parentLeftOutByAFilterIsExplained()
{
    TestRepository repository;
    repository.commit(u"Fix one"_s);
    repository.commit(u"Other"_s);
    repository.commit(u"Fix two"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    app.press(Qt::CTRL | Qt::Key_E);
    QTest::keyClicks(QApplication::focusWidget(), u"fix"_s);
    app.press(Qt::Key_Return);
    QTRY_COMPARE(app.subjects(), QStringList({u"Fix two"_s, u"Fix one"_s}));
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Fix two"_s}));
    app.press(Qt::CTRL | Qt::Key_1);

    app.press(Qt::CTRL | Qt::Key_P);

    QCOMPARE(app.selectedSubjects(), QStringList());
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Other"_s}));
}

void TestGridNavigation::backAndForward()
{
    const TestRepository repository = Fixtures::linear(5);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 5"_s}));
    QVERIFY(!isEnabled(app, u"Back"_s));
    app.clickCommit(u"Commit 1"_s);
    app.clickCommit(u"Commit 3"_s);
    QVERIFY(isEnabled(app, u"Back"_s));
    QVERIFY(!isEnabled(app, u"Forward"_s));

    app.press(Qt::ALT | Qt::Key_Left);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 1"_s}));
    app.press(Qt::ALT | Qt::Key_Left);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 5"_s}));
    QVERIFY(!isEnabled(app, u"Back"_s));

    app.press(Qt::ALT | Qt::Key_Right);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 1"_s}));
    app.press(Qt::ALT | Qt::Key_Right);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
    QVERIFY(!isEnabled(app, u"Forward"_s));
}

void TestGridNavigation::selectingAfterGoingBackDropsTheWayForward()
{
    const TestRepository repository = Fixtures::linear(5);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 5"_s}));
    app.clickCommit(u"Commit 1"_s);
    app.press(Qt::ALT | Qt::Key_Left);

    app.clickCommit(u"Commit 2"_s);

    QVERIFY(!isEnabled(app, u"Forward"_s));
    app.press(Qt::ALT | Qt::Key_Left);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 5"_s}));
}

void TestGridNavigation::backSkipsCommitsThatAreGone()
{
    const TestRepository repository = Fixtures::linear(5);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 5"_s}));
    app.clickCommit(u"Commit 1"_s);
    app.clickCommit(u"Commit 5"_s);
    app.clickCommit(u"Commit 2"_s);
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"HEAD~1"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.subjects().size(), 4);

    app.press(Qt::ALT | Qt::Key_Left);

    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 1"_s}));
}

void TestGridNavigation::backWorksFromTheCommitTab()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
    app.clickCommit(u"Commit 1"_s);
    app.press(Qt::CTRL | Qt::Key_2);

    app.press(Qt::ALT | Qt::Key_Left);

    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
}

void TestGridNavigation::backReturnsToUncommittedWork()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
    app.clickCommit(u"Working directory"_s);
    app.clickCommit(u"Commit 1"_s);

    app.press(Qt::ALT | Qt::Key_Left);
    QCOMPARE(app.selectedWorkingRows().size(), 1);
    QCOMPARE(app.selectedSubjects(), QStringList());
    app.press(Qt::ALT | Qt::Key_Left);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
}

void TestGridNavigation::backReturnsFromAHiddenCommit()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
    app.press(Qt::CTRL | Qt::Key_E);
    QTest::keyClicks(QApplication::focusWidget(), u"commit 3"_s);
    app.press(Qt::Key_Return);
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
    app.press(Qt::CTRL | Qt::Key_P);
    QCOMPARE(app.selectedSubjects(), QStringList());

    app.press(Qt::ALT | Qt::Key_Left);

    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
}

void TestGridNavigation::currentCommit()
{
    const TestRepository repository = Fixtures::detachedHead();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
    app.clickCommit(u"Commit 3"_s);

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_C);

    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
}

void TestGridNavigation::navigationNeedsARepository()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
    app.clickCommit(u"Commit 2"_s);

    app.press(Qt::CTRL | Qt::Key_W);

    const QStringList items{u"Go to Commit…"_s, u"Go to Parent"_s, u"Go to Child"_s, u"Go to First Parent"_s, u"Go to Last Parent"_s, u"Back"_s, u"Forward"_s, u"Go to Current Commit"_s};
    for (const QString &item : items) {
        QVERIFY2(app.menuItem(u"Navigate"_s, item), qPrintable(item));
        QVERIFY2(!isEnabled(app, item), qPrintable(item));
    }
}

void TestGridNavigation::goToCommit_data()
{
    const TestRepository repository = withRefs(); // Its ids are the same every time.
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("subject");
    QTest::newRow("full SHA") << repository.id(u"HEAD~1"_s) << u"Commit 2"_s;
    QTest::newRow("short SHA") << repository.id(u"HEAD~2"_s).first(7) << u"Commit 1"_s;
    QTest::newRow("SHA pasted with spaces") << u"  "_s + repository.id(u"HEAD~2"_s) + u' ' << u"Commit 1"_s;
    QTest::newRow("annotated tag") << u"v1"_s << u"Commit 1"_s;
    QTest::newRow("branch") << u"topic"_s << u"Commit 2"_s;
    QTest::newRow("remote branch") << u"origin/topic"_s << u"Commit 2"_s;
}

void TestGridNavigation::goToCommit()
{
    QFETCH(const QString, text);
    QFETCH(const QString, subject);
    const TestRepository repository = withRefs();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));

    goTo(app, text);

    QTRY_COMPARE(app.selectedSubjects(), QStringList({subject}));
    QVERIFY(!app.shows(u"goToCommitDialog"_s));
}

void TestGridNavigation::goToCommitExplainsWhenThereIsNoMatch_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("unknown name") << u"nonsense"_s;
    QTest::newRow("unknown SHA") << u"0123456789"_s;
    QTest::newRow("looks like an option") << u"--all"_s;
    QTest::newRow("exclusion") << u"^main"_s;
    QTest::newRow("range") << u"v1..main"_s;
}

void TestGridNavigation::goToCommitExplainsWhenThereIsNoMatch()
{
    QFETCH(const QString, text);
    const TestRepository repository = withRefs();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));

    goTo(app, text);

    QTRY_VERIFY2(goToProblem(app).contains(text), qPrintable(goToProblem(app)));
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
    // The dialog stays open for another try.
    auto *field = app.find<QLineEdit>(u"goToCommitText"_s);
    QVERIFY(field);
    field->clear();
    QTest::keyClicks(field, u"topic"_s);
    QCOMPARE(goToProblem(app), QString());
    QTest::keyClick(field, Qt::Key_Return);
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
}

void TestGridNavigation::goToCommitExplainsAnAmbiguousSha()
{
    const TestRepository repository = Fixtures::large(1000);
    QString ambiguous;
    QSet<QString> starts;
    const QStringList ids = repository.git({u"rev-list"_s, u"--all"_s}).split(u'\n');
    for (const QString &id : ids) {
        if (starts.contains(id.first(4))) {
            ambiguous = id.first(4);
        }
        starts << id.first(4);
    }
    QVERIFY(!ambiguous.isEmpty());
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1000);

    goTo(app, ambiguous);

    QTRY_VERIFY2(goToProblem(app).contains(u"more than one"_s), qPrintable(goToProblem(app)));
}

void TestGridNavigation::goToCommitExplainsACommitThatNoBranchLeadsTo()
{
    const TestRepository repository = Fixtures::linear();
    const QString abandoned = repository.id();
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"HEAD~1"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));

    goTo(app, abandoned);

    QTRY_VERIFY2(app.message().contains(abandoned.first(7)), qPrintable(app.message()));
    QVERIFY2(app.message().contains(u"no branch or tag"_s), qPrintable(app.message()));
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
}

void TestGridNavigation::goToCommitWithAFilter()
{
    const TestRepository repository = withRefs();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 3"_s}));
    app.press(Qt::CTRL | Qt::Key_E);
    QTest::keyClicks(QApplication::focusWidget(), u"commit 3"_s);
    app.press(Qt::Key_Return);
    QTRY_COMPARE(app.subjects(), QStringList({u"Commit 3"_s}));

    goTo(app, u"topic"_s);

    QTRY_COMPARE(app.selectedSubjects(), QStringList());
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
}

APP_TEST_MAIN(TestGridNavigation)
#include "test_gridnavigation.moc"
