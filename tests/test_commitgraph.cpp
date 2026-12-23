#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAccessible>
#include <QAccessibleTableInterface>
#include <QApplication>
#include <QDeadlineTimer>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QStyledItemDelegate>
#include <QTreeView>

using namespace Qt::StringLiterals;

namespace
{
/// What a screen reader says about a row.
QString describeRow(const QTreeView *grid, int row)
{
    // Accessible descriptions reach the screen reader through this interface.
    QAccessibleTableInterface *table = QAccessible::queryAccessibleInterface(const_cast<QTreeView *>(grid))->tableInterface();
    // The view lays out newly loaded rows a moment after the model has them.
    if (!QTest::qWaitFor([table, row] { return row < table->rowCount(); })) {
        return u"The view has no row %1"_s.arg(row);
    }
    return table->cellAt(row, 0)->text(QAccessible::Description);
}

QString describe(const AppDriver &app, const QString &subject)
{
    auto *grid = app.find<QTreeView>(u"revisionGrid"_s);
    const int row = app.commitIndex(subject).row();
    if (!grid || row < 0) {
        return u"There is no row for "_s + subject;
    }
    return describeRow(grid, row);
}

/// The abbreviated id of the commit with this subject, as the SHA column shows it.
QString sha(const AppDriver &app, const QString &subject)
{
    return app.gridColumn(u"SHA"_s).value(app.subjects().indexOf(subject));
}

void switchTo(const TestRepository &repository, const QStringList &arguments)
{
    repository.git(QStringList{u"switch"_s, u"--quiet"_s} + arguments);
}

/// Processes events only until the first rows are there, so that the rest of the history is still loading.
bool waitForFirstRows(const AppDriver &app)
{
    const QDeadlineTimer deadline(10000);
    while (app.subjects().isEmpty() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
    }
    return !app.subjects().isEmpty();
}

/// Paints nothing, but notes which rows it was asked to paint.
class PaintRecorder : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *, const QStyleOptionViewItem &, const QModelIndex &index) const override
    {
        rows.insert(index.row());
    }
    mutable QSet<int> rows;
};
}

class TestCommitGraph : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void linearHistoryStaysInOneLane();
    void branchJoinsTheLaneOfItsParent();
    void mergeOpensALaneForItsOtherParent();
    void octopusMergeOpensALaneForEachParent();
    void mergeJoinsALaneAlreadyLeadingToItsParent();
    void unrelatedHistoriesAreNotConnected();
    void everyLineLeadsToTheParent();
    void rowsAreUsableWhileHistoryLoads();
    void onlyVisibleRowsArePainted();
    void graphColumnFitsTheVisibleLanes();
};

void TestCommitGraph::linearHistoryStaysInOneLane()
{
    const TestRepository repository = Fixtures::linear();

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects().size(), 3);
    const QString second = repository.id(u"HEAD~1"_s).first(7);
    const QString first = repository.id(u"HEAD~2"_s).first(7);
    QCOMPARE(describe(app, u"Commit 3"_s), u"Lane 1. Parent %1 in lane 1."_s.arg(second));
    QCOMPARE(describe(app, u"Commit 2"_s), u"Lane 1. Parent %1 in lane 1."_s.arg(first));
    QCOMPARE(describe(app, u"Commit 1"_s), u"Lane 1. No parents."_s);
}

void TestCommitGraph::branchJoinsTheLaneOfItsParent()
{
    TestRepository repository;
    repository.commit(u"Base"_s);
    switchTo(repository, {u"--create"_s, u"feature"_s});
    repository.commit(u"Feature work"_s);
    switchTo(repository, {u"main"_s});
    repository.commit(u"Main work"_s);

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"Main work"_s, u"Feature work"_s, u"Base"_s}));
    const QString base = sha(app, u"Base"_s);
    QCOMPARE(describe(app, u"Main work"_s), u"Lane 1. Parent %1 in lane 1."_s.arg(base));
    QCOMPARE(describe(app, u"Feature work"_s), u"Lane 2. Parent %1 in lane 1. Passing: lane 1."_s.arg(base));
    QCOMPARE(describe(app, u"Base"_s), u"Lane 1. No parents."_s);
}

void TestCommitGraph::mergeOpensALaneForItsOtherParent()
{
    const TestRepository repository = Fixtures::merged();

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"Merge feature"_s, u"Feature work"_s, u"Main work"_s, u"Base"_s}));
    const QString base = sha(app, u"Base"_s);
    QCOMPARE(describe(app, u"Merge feature"_s),
             u"Lane 1. Parent %1 in lane 1. Parent %2 in lane 2."_s.arg(sha(app, u"Main work"_s), sha(app, u"Feature work"_s)));
    QCOMPARE(describe(app, u"Feature work"_s), u"Lane 2. Parent %1 in lane 1, through lane 2. Passing: lane 1."_s.arg(base));
    QCOMPARE(describe(app, u"Main work"_s), u"Lane 1. Parent %1 in lane 1. Passing: lane 2 into lane 1."_s.arg(base));
    QCOMPARE(describe(app, u"Base"_s), u"Lane 1. No parents."_s);
}

void TestCommitGraph::octopusMergeOpensALaneForEachParent()
{
    TestRepository repository;
    repository.commit(u"Base"_s);
    for (const QString &branch : {u"one"_s, u"two"_s}) {
        switchTo(repository, {u"--create"_s, branch, u"main"_s});
        repository.commit(u"Work "_s + branch);
    }
    switchTo(repository, {u"main"_s});
    repository.commit(u"Main work"_s);
    repository.git({u"merge"_s, u"--quiet"_s, u"-m"_s, u"Octopus"_s, u"one"_s, u"two"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"Octopus"_s, u"Work two"_s, u"Work one"_s, u"Main work"_s, u"Base"_s}));
    const QString base = sha(app, u"Base"_s);
    QCOMPARE(describe(app, u"Octopus"_s),
             u"Lane 1. Parent %1 in lane 1. Parent %2 in lane 2. Parent %3 in lane 3."_s.arg(sha(app, u"Main work"_s),
                                                                                              sha(app, u"Work one"_s),
                                                                                              sha(app, u"Work two"_s)));
    QCOMPARE(describe(app, u"Work two"_s), u"Lane 3. Parent %1 in lane 1, through lane 3. Passing: lane 1, lane 2."_s.arg(base));
    QCOMPARE(describe(app, u"Work one"_s), u"Lane 2. Parent %1 in lane 1, through lane 2. Passing: lane 1, lane 3 into lane 2."_s.arg(base));
    QCOMPARE(describe(app, u"Main work"_s), u"Lane 1. Parent %1 in lane 1. Passing: lane 2 into lane 1."_s.arg(base));
    QCOMPARE(describe(app, u"Base"_s), u"Lane 1. No parents."_s);
}

void TestCommitGraph::mergeJoinsALaneAlreadyLeadingToItsParent()
{
    TestRepository repository;
    repository.commit(u"Base"_s);
    switchTo(repository, {u"--create"_s, u"release"_s});
    repository.commit(u"Release work"_s);
    switchTo(repository, {u"main"_s});
    repository.commit(u"Shared"_s);
    switchTo(repository, {u"release"_s});
    repository.git({u"merge"_s, u"--quiet"_s, u"-m"_s, u"Merge main"_s, u"main"_s});
    switchTo(repository, {u"main"_s});
    repository.commit(u"Newest"_s);

    AppDriver app({repository.path()});

    // "Shared" is the parent of both the first and the second row.
    QTRY_COMPARE(app.subjects(), QStringList({u"Newest"_s, u"Merge main"_s, u"Shared"_s, u"Release work"_s, u"Base"_s}));
    const QString shared = sha(app, u"Shared"_s);
    const QString base = sha(app, u"Base"_s);
    QCOMPARE(describe(app, u"Newest"_s), u"Lane 1. Parent %1 in lane 1."_s.arg(shared));
    QCOMPARE(describe(app, u"Merge main"_s),
             u"Lane 2. Parent %1 in lane 2. Parent %2 in lane 1. Passing: lane 1."_s.arg(sha(app, u"Release work"_s), shared));
    QCOMPARE(describe(app, u"Shared"_s), u"Lane 1. Parent %1 in lane 1. Passing: lane 2."_s.arg(base));
    QCOMPARE(describe(app, u"Release work"_s), u"Lane 2. Parent %1 in lane 1. Passing: lane 1."_s.arg(base));
    QCOMPARE(describe(app, u"Base"_s), u"Lane 1. No parents."_s);
}

void TestCommitGraph::unrelatedHistoriesAreNotConnected()
{
    TestRepository repository;
    repository.commit(u"Old root"_s);
    repository.commit(u"Old work"_s);
    switchTo(repository, {u"--orphan"_s, u"pages"_s});
    repository.commit(u"New root"_s);
    repository.commit(u"New work"_s);

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"New work"_s, u"New root"_s, u"Old work"_s, u"Old root"_s}));
    QCOMPARE(describe(app, u"New work"_s), u"Lane 1. Parent %1 in lane 1."_s.arg(sha(app, u"New root"_s)));
    QCOMPARE(describe(app, u"New root"_s), u"Lane 1. No parents."_s);
    QCOMPARE(describe(app, u"Old work"_s), u"Lane 1. Parent %1 in lane 1."_s.arg(sha(app, u"Old root"_s)));
    QCOMPARE(describe(app, u"Old root"_s), u"Lane 1. No parents."_s);
}

void TestCommitGraph::everyLineLeadsToTheParent()
{
    constexpr int count = 1500;
    const TestRepository repository = Fixtures::large(count);
    const QStringList log = repository.git({u"log"_s, u"--topo-order"_s, u"--all"_s, u"--format=%h %p"_s}).split(u'\n');
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), count);
    const auto *grid = app.find<QTreeView>(u"revisionGrid"_s);

    const int firstRow = app.workingRows().size();

    struct Row {
        int lane;
        QMap<int, int> passing;
        QMap<QString, int> parents;
    };
    QList<Row> rows;
    QHash<QString, int> rowOf;
    const QStringList shas = app.gridColumn(u"SHA"_s);
    static const QRegularExpression lanePattern(u"^Lane (\\d+)\\."_s);
    static const QRegularExpression parentPattern(u"Parent (\\w+) in lane (\\d+)(?:, through lane (\\d+))?\\."_s);
    static const QRegularExpression passingPattern(u"lane (\\d+)(?: into lane (\\d+))?"_s);
    for (int index = 0; index < count; ++index) {
        rowOf.insert(shas[index], index);
        const QString text = describeRow(grid, firstRow + index);
        Row row{.lane = lanePattern.match(text).captured(1).toInt(), .passing = {}, .parents = {}};
        for (const auto &match : parentPattern.globalMatch(text)) {
            row.parents.insert(match.captured(1), (match.hasCaptured(3) ? match.captured(3) : match.captured(2)).toInt());
        }
        const QString passing = text.section(u"Passing: "_s, 1);
        for (const auto &match : passingPattern.globalMatch(passing)) {
            const int from = match.captured(1).toInt();
            row.passing.insert(from, match.hasCaptured(2) ? match.captured(2).toInt() : from);
        }
        rows << row;
    }

    for (int index = 0; index < count; ++index) {
        const QStringList expected = log[index].split(u' ', Qt::SkipEmptyParts);
        QCOMPARE(shas[index], expected[0]);
        QCOMPARE(QSet<QString>(rows[index].parents.keyBegin(), rows[index].parents.keyEnd()), QSet<QString>(expected.begin() + 1, expected.end()));
        for (const auto &[parent, through] : rows[index].parents.asKeyValueRange()) {
            // Follow the line down to the first commit in its way.
            int lane = through;
            int at = index + 1;
            while (at < count && rows[at].lane != lane) {
                QVERIFY2(rows[at].passing.contains(lane), qPrintable(u"The line from row %1 breaks off at row %2"_s.arg(index).arg(at)));
                lane = rows[at].passing.value(lane);
                ++at;
            }
            QCOMPARE(at, rowOf.value(parent));
        }
    }
}

void TestCommitGraph::rowsAreUsableWhileHistoryLoads()
{
    constexpr int count = 20000;
    const TestRepository repository = Fixtures::large(count);
    AppDriver app({repository.path()});
    QVERIFY(waitForFirstRows(app));
    auto *grid = app.find<QTreeView>(u"revisionGrid"_s);

    app.press(Qt::Key_Home);
    app.press(Qt::Key_End);

    const QPersistentModelIndex current = grid->currentIndex();
    const QString subject = current.data().toString();
    const int loaded = app.subjects().size();
    const int lastRow = app.workingRows().size() + loaded - 1;
    QVERIFY2(loaded < count, "The history finished loading before the grid could be used");
    QCOMPARE(current.row(), lastRow);
    QVERIFY2(describeRow(grid, lastRow).contains(u"is not loaded yet."_s), qPrintable(describeRow(grid, lastRow)));

    QTRY_COMPARE(app.subjects().size(), count);
    QCOMPARE(app.subjects(), repository.git({u"log"_s, u"--topo-order"_s, u"--all"_s, u"--format=%s"_s}).split(u'\n'));
    // Loading the rest doesn't disturb what the user was looking at.
    QCOMPARE(grid->currentIndex(), QModelIndex(current));
    QCOMPARE(grid->currentIndex().data().toString(), subject);
    QVERIFY(grid->viewport()->rect().intersects(grid->visualRect(current)));
    QVERIFY(!describeRow(grid, lastRow).contains(u"not loaded"_s));
}

void TestCommitGraph::onlyVisibleRowsArePainted()
{
    constexpr int count = 5000;
    const TestRepository repository = Fixtures::large(count);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), count);
    auto *grid = app.find<QTreeView>(u"revisionGrid"_s);
    PaintRecorder recorder;
    grid->setItemDelegate(&recorder);

    grid->verticalScrollBar()->setValue(grid->verticalScrollBar()->maximum() / 2);
    recorder.rows.clear();
    grid->viewport()->repaint();

    const int first = grid->indexAt(QPoint(0, 0)).row();
    const int last = grid->indexAt(QPoint(0, grid->viewport()->height() - 1)).row();
    QVERIFY(first > 0 && last > first && last < count - 1);
    QCOMPARE(recorder.rows.size(), last - first + 1);
    QVERIFY(recorder.rows.contains(first) && recorder.rows.contains(last));
}

void TestCommitGraph::graphColumnFitsTheVisibleLanes()
{
    const TestRepository narrow = Fixtures::linear();
    const TestRepository wide = Fixtures::large(200);
    AppDriver app({narrow.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    // The graph comes first, before the message.
    const auto *grid = app.find<QTreeView>(u"revisionGrid"_s);
    const auto graphWidth = [grid] {
        return grid->visualRect(grid->model()->index(0, 0)).left();
    };
    QTRY_VERIFY(graphWidth() > 0);
    const int oneLane = graphWidth();

    app.openWithPicker(wide.path());

    QTRY_COMPARE(app.subjects().size(), 200);
    QTRY_VERIFY2(graphWidth() > 2 * oneLane, qPrintable(u"%1 then %2"_s.arg(oneLane).arg(graphWidth())));
}

APP_TEST_MAIN(TestCommitGraph)
#include "test_commitgraph.moc"
