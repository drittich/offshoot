#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QDateTime>
#include <QHeaderView>
#include <QScopeGuard>
#include <QScrollBar>
#include <QTreeView>

using namespace Qt::StringLiterals;

namespace
{
/// The subjects of the rows with a tinted background.
QStringList highlighted(const AppDriver &app)
{
    const auto *grid = app.find<QAbstractItemView>(u"revisionGrid"_s);
    QStringList subjects;
    for (int row = 0; grid && row < grid->model()->rowCount(); ++row) {
        const QModelIndex index = grid->model()->index(row, 0);
        if (index.data(Qt::BackgroundRole).value<QBrush>().style() != Qt::NoBrush) {
            subjects << index.data().toString();
        }
    }
    return subjects;
}

/// The subject of the row at the top of the visible part.
QString topSubject(const AppDriver &app)
{
    const auto *grid = app.find<QAbstractItemView>(u"revisionGrid"_s);
    return grid ? grid->indexAt(QPoint(0, 0)).siblingAtColumn(0).data().toString() : QString();
}

/// How far down the visible part a commit is, or -1.
int heightOf(const AppDriver &app, const QString &subject)
{
    const auto *grid = app.find<QAbstractItemView>(u"revisionGrid"_s);
    const QRect rect = grid ? grid->visualRect(app.commitIndex(subject)) : QRect();
    return rect.isValid() && grid->viewport()->rect().intersects(rect) ? rect.top() : -1;
}

/// Scrolls so that this commit is at the top.
void scrollTo(const AppDriver &app, const QString &subject)
{
    app.find<QAbstractItemView>(u"revisionGrid"_s)->verticalScrollBar()->setValue(app.commitIndex(subject).row());
}
}

class TestGridView : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void selectedAuthorsCommitsAreHighlighted();
    void datesAreRelativeOrAbsolute();
    void relativeDates_data();
    void relativeDates();
    void refreshKeepsTheScrollPosition();
    void refreshKeepsTheScrollPositionAwayFromTheSelection();
    void refreshAtTheTopShowsNewCommits();
    void refreshKeepsSeveralSelectedCommits();
    void refreshKeepsUncommittedWorkSelected();
    void uncommittedWorkHasNoDate();
    void refreshSelectsHeadWhenTheSelectedCommitIsGone();
    void refreshKeepsItsPlaceWhenTheTopCommitIsGone();
    void refreshFindsAPlaceDeepInALargeHistory();
    void columnsFollowTheFont();
};

void TestGridView::selectedAuthorsCommitsAreHighlighted()
{
    TestRepository repository;
    const QString ada = u"Ada Lovelace <ada@example.com>"_s;
    repository.commit(u"One"_s, ada);
    repository.commit(u"Two"_s);
    repository.commit(u"Three"_s, ada);
    repository.commit(u"Four"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Four"_s}));
    QCOMPARE(highlighted(app), QStringList({u"Four"_s, u"Two"_s}));

    app.clickCommit(u"One"_s);

    QCOMPARE(highlighted(app), QStringList({u"Three"_s, u"One"_s}));
}

void TestGridView::datesAreRelativeOrAbsolute()
{
    const TestRepository repository = Fixtures::linear(1);
    {
        AppDriver app({repository.path()});
        QTRY_COMPARE(app.subjects().size(), 1);
        QVERIFY2(app.gridColumn(u"Date"_s)[0].endsWith(u" years ago"_s), qPrintable(app.gridColumn(u"Date"_s)[0]));
        QAction *item = app.menuItem(u"View"_s, u"Show Relative Dates"_s);
        QVERIFY(item && item->isChecked());

        item->trigger();

        QVERIFY(!item->isChecked());
        const QString date = app.gridColumn(u"Date"_s)[0];
        QVERIFY2(date.contains(u"2024"_s) && date.contains(u"12:00"_s), qPrintable(date));
    }
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1);
    QVERIFY(app.gridColumn(u"Date"_s)[0].contains(u"2024"_s));
    QVERIFY(!app.menuItem(u"View"_s, u"Show Relative Dates"_s)->isChecked());
}

void TestGridView::relativeDates_data()
{
    constexpr qint64 hour = 3600;
    constexpr qint64 day = 24 * hour;
    QTest::addColumn<qint64>("secondsAgo");
    QTest::addColumn<QString>("text");
    // Half a unit extra, so that the time the test takes doesn't matter.
    QTest::newRow("seconds") << qint64(5) << u"just now"_s;
    QTest::newRow("minute") << qint64(90) << u"1 minute ago"_s;
    QTest::newRow("minutes") << qint64(59 * 60 + 5) << u"59 minutes ago"_s;
    QTest::newRow("hours") << 23 * hour + 1800 << u"23 hours ago"_s;
    QTest::newRow("day") << day + 12 * hour << u"1 day ago"_s;
    QTest::newRow("days") << 6 * day + 12 * hour << u"6 days ago"_s;
    QTest::newRow("weeks") << 15 * day << u"2 weeks ago"_s;
    QTest::newRow("months") << 100 * day << u"3 months ago"_s;
    QTest::newRow("almost a year") << 364 * day << u"11 months ago"_s;
    QTest::newRow("years") << 800 * day << u"2 years ago"_s;
}

void TestGridView::relativeDates()
{
    QFETCH(const qint64, secondsAgo);
    QFETCH(const QString, text);
    TestRepository repository;
    repository.commit(u"Commit"_s);
    const QString date = QDateTime::currentDateTimeUtc().addSecs(-secondsAgo).toString(Qt::ISODate);
    repository.git({u"commit"_s, u"--quiet"_s, u"--amend"_s, u"--no-edit"_s, u"--date"_s, date});

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.gridColumn(u"Date"_s), QStringList({text}));
}

void TestGridView::refreshKeepsTheScrollPosition()
{
    TestRepository repository = Fixtures::linear(80);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 80);
    app.clickCommit(u"Commit 40"_s);
    scrollTo(app, u"Commit 44"_s);
    const QString top = topSubject(app);
    const int height = heightOf(app, u"Commit 40"_s);
    QVERIFY(height > 0);

    repository.commit(u"New"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects().size(), 81);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 40"_s}));
    QCOMPARE(topSubject(app), top);
    QCOMPARE(heightOf(app, u"Commit 40"_s), height);
}

void TestGridView::refreshKeepsTheScrollPositionAwayFromTheSelection()
{
    TestRepository repository = Fixtures::linear(80);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 80);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 80"_s}));
    scrollTo(app, u"Commit 40"_s);
    const QString top = topSubject(app);

    repository.commit(u"New"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects().size(), 81);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 80"_s}));
    QCOMPARE(topSubject(app), top);
}

void TestGridView::refreshAtTheTopShowsNewCommits()
{
    TestRepository repository = Fixtures::linear(80);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 80);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 80"_s}));

    repository.commit(u"New"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects().size(), 81);
    QCOMPARE(heightOf(app, u"Working directory"_s), 0);
    QVERIFY(heightOf(app, u"New"_s) > 0);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 80"_s}));
}

void TestGridView::refreshKeepsSeveralSelectedCommits()
{
    TestRepository repository = Fixtures::linear(5);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 5);
    app.clickCommit(u"Commit 2"_s);
    app.clickCommit(u"Commit 4"_s, Qt::ControlModifier);

    repository.commit(u"New"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects().size(), 6);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 4"_s, u"Commit 2"_s}));
    QCOMPARE(highlighted(app).size(), 6);
}

void TestGridView::refreshKeepsUncommittedWorkSelected()
{
    TestRepository repository = Fixtures::linear(80);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 80);
    app.clickCommit(u"Commit index"_s);
    app.clickCommit(u"Commit 79"_s, Qt::ControlModifier);

    repository.commit(u"New"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects().size(), 81);
    QCOMPARE(app.selectedWorkingRows().size(), 1);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 79"_s}));
}

void TestGridView::uncommittedWorkHasNoDate()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);

    const QModelIndex index = app.commitIndex(u"Working directory"_s);
    for (int column = 1; column < index.model()->columnCount(); ++column) {
        QCOMPARE(index.siblingAtColumn(column).data().toString(), QString());
    }
}

void TestGridView::refreshSelectsHeadWhenTheSelectedCommitIsGone()
{
    const TestRepository repository = Fixtures::linear(80);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 80"_s}));

    repository.git({u"commit"_s, u"--quiet"_s, u"--amend"_s, u"--message"_s, u"Amended"_s});
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Amended"_s}));
    QCOMPARE(heightOf(app, u"Working directory"_s), 0);
    QCOMPARE(app.message(), QString());
}

void TestGridView::refreshKeepsItsPlaceWhenTheTopCommitIsGone()
{
    // From the top: 20 commits only on main, 30 only on side, and 40 on both.
    TestRepository repository = Fixtures::linear(40);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"side"_s});
    for (int number = 1; number <= 30; ++number) {
        repository.commit(u"Side %1"_s.arg(number));
    }
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    for (int number = 1; number <= 20; ++number) {
        repository.commit(u"Main %1"_s.arg(number));
    }
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 90);
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Main 20"_s}));
    scrollTo(app, u"Side 3"_s);
    QCOMPARE(topSubject(app), u"Side 3"_s);
    const int height = heightOf(app, u"Commit 40"_s);
    QVERIFY(height > 0);

    repository.git({u"branch"_s, u"--delete"_s, u"--force"_s, u"side"_s});
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects().size(), 60);
    QCOMPARE(heightOf(app, u"Commit 40"_s), height);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Main 20"_s}));
}

void TestGridView::refreshFindsAPlaceDeepInALargeHistory()
{
    const TestRepository repository = Fixtures::large(20'000);
    AppDriver app({repository.path()});
    QTRY_COMPARE_WITH_TIMEOUT(app.subjects().size(), 20'000, 30'000);
    scrollTo(app, app.subjects().at(15'000));
    const QString top = topSubject(app);

    // The new branch makes the refresh visible once it has finished.
    repository.git({u"branch"_s, u"extra"_s, repository.git({u"commit-tree"_s, u"-p"_s, u"HEAD"_s, u"-m"_s, u"Extra"_s, u"HEAD^{tree}"_s})});
    app.press(Qt::Key_F5);

    QTRY_COMPARE_WITH_TIMEOUT(app.subjects().size(), 20'001, 30'000);
    QCOMPARE(topSubject(app), top);
}

void TestGridView::columnsFollowTheFont()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.subjects().isEmpty());
    const auto *grid = app.find<QTreeView>(u"revisionGrid"_s);
    const auto width = [grid](const QString &title) {
        for (int column = 0; column < grid->header()->count(); ++column) {
            if (grid->model()->headerData(column, Qt::Horizontal).toString() == title) {
                return grid->columnWidth(column);
            }
        }
        return 0;
    };
    const int author = width(u"Author"_s);
    const int date = width(u"Date"_s);
    const int hash = width(u"SHA"_s);
    QVERIFY(author > 0 && date > 0 && hash > 0);

    const QFont usual = QApplication::font();
    const auto restore = qScopeGuard([&usual] {
        QApplication::setFont(usual);
    });
    QFont large = usual;
    large.setPointSizeF(usual.pointSizeF() * 2);
    QApplication::setFont(large);

    QTRY_VERIFY(width(u"Author"_s) > 1.7 * author);
    QVERIFY(width(u"Date"_s) > 1.7 * date);
    QVERIFY(width(u"SHA"_s) > 1.7 * hash);
}

APP_TEST_MAIN(TestGridView)
#include "test_gridview.moc"
