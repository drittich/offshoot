#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTimer>
#include <QTreeView>

#include <algorithm>

using namespace Qt::StringLiterals;

/// Opt-in: checks the performance target for large histories. See docs/development.md.
class BenchmarkHistory : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void firstRowsAndScrolling();
    void filtering_data();
    void filtering();
    void refreshingLargeSelection_data();
    void refreshingLargeSelection();
};

namespace
{
/// Unoptimised builds take about half as long again to load everything, so say which kind this is.
#ifdef __OPTIMIZE__
constexpr char buildKind[] = "optimised";
#else
constexpr char buildKind[] = "UNOPTIMISED";
#endif

QByteArray loadAverage()
{
    QFile file(u"/proc/loadavg"_s);
    return file.open(QIODevice::ReadOnly) ? file.readAll().simplified() : QByteArray("unknown");
}
}

void BenchmarkHistory::firstRowsAndScrolling()
{
    constexpr int count = 100'000;
    const TestRepository repository = Fixtures::large(count);
    repository.git({u"rev-list"_s, u"--count"_s, u"--all"_s}); // Warms the disk cache.

    for (int run = 1; run <= 3; ++run) {
        QElapsedTimer timer;
        timer.start();
        AppDriver app({repository.path()});
        const auto *grid = app.find<QTreeView>(u"revisionGrid"_s);
        const auto loaded = [&grid, &app] {
            grid = grid ? grid : app.find<QTreeView>(u"revisionGrid"_s);
            // The first two rows are for uncommitted work.
            return grid ? std::max(0, grid->model()->rowCount() - 2) : 0;
        };
        while (loaded() == 0 && timer.elapsed() < 60'000) {
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
        }
        grid->viewport()->repaint();
        const qint64 firstRows = timer.elapsed();

        // Keep scrolling as if dragging the scroll bar. Any longer gap between frames is a stutter.
        QList<qint64> frames;
        QElapsedTimer frame;
        frame.start();
        int step = 0;
        QTimer scroll;
        connect(&scroll, &QTimer::timeout, &scroll, [&] {
            QScrollBar *bar = grid->verticalScrollBar();
            bar->setValue(int(qint64(bar->maximum()) * (++step % 100) / 100));
            grid->viewport()->repaint();
            frames << frame.restart();
        });
        scroll.start(16);
        while (loaded() < count && timer.elapsed() < 60'000) {
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
        }
        const qint64 allRows = timer.elapsed();
        scroll.stop();
        std::ranges::sort(frames);

        QCOMPARE(loaded(), count);
        qInfo("Run %d: first rows %lld ms, all %d rows %lld ms; while loading, %lld frames, median %lld ms, longest %lld ms; %s build, load average %s",
              run,
              firstRows,
              count,
              allRows,
              qint64(frames.size()),
              frames.isEmpty() ? 0 : frames[frames.size() / 2],
              frames.isEmpty() ? 0 : frames.last(),
              buildKind,
              loadAverage().constData());
        QVERIFY2(firstRows < 1000, "The first rows took longer than the one-second target");
    }
}

void BenchmarkHistory::filtering_data()
{
    QTest::addColumn<QString>("field");
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("matches");
    QTest::newRow("message, few matches") << u"filterMessage"_s << u"change 123"_s << 111;
    QTest::newRow("message, all match") << u"filterMessage"_s << u"change"_s << 100'000;
    QTest::newRow("path") << u"filterPath"_s << u"folder7"_s << 4'000; // Half are merges.
}

void BenchmarkHistory::filtering()
{
    QFETCH(const QString, field);
    QFETCH(const QString, text);
    QFETCH(const int, matches);
    constexpr int count = 100'000;
    static const TestRepository repository = Fixtures::large(count, true);
    AppDriver app({repository.path()});
    const auto rows = [&app] {
        const auto *grid = app.find<QTreeView>(u"revisionGrid"_s);
        // Without the rows for the working directory and the index.
        return grid ? std::max(0, grid->model()->rowCount() - 2) : 0;
    };
    QTRY_COMPARE_WITH_TIMEOUT(rows(), count, 60'000);

    for (int run = 1; run <= 3; ++run) {
        app.press(Qt::CTRL | Qt::Key_I);
        auto *edit = app.find<QLineEdit>(field);
        QVERIFY(edit);
        edit->setText(text);
        QElapsedTimer timer;
        timer.start();
        QTest::keyClick(edit, Qt::Key_Return);

        // Longer gaps between ticks are times when the window didn't respond.
        qint64 longestGap = 0;
        QElapsedTimer gap;
        gap.start();
        QTimer tick;
        connect(&tick, &QTimer::timeout, &tick, [&] {
            longestGap = std::max(longestGap, gap.restart());
        });
        tick.start(1);
        while (rows() < matches && timer.elapsed() < 60'000) {
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
        }
        app.find<QTreeView>(u"revisionGrid"_s)->viewport()->repaint();
        const qint64 shown = timer.elapsed();
        longestGap = std::max(longestGap, gap.elapsed());

        QCOMPARE(rows(), matches);
        qInfo("Run %d: %d of %d commits shown after %lld ms, longest freeze %lld ms; %s build, load average %s",
              run,
              matches,
              count,
              shown,
              longestGap,
              buildKind,
              loadAverage().constData());
        app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
        QTRY_COMPARE_WITH_TIMEOUT(rows(), count, 60'000);
    }
}

void BenchmarkHistory::refreshingLargeSelection_data()
{
    QTest::addColumn<int>("count");
    QTest::addColumn<bool>("everyOther");
    QTest::newRow("20,000, all") << 20'000 << false;
    QTest::newRow("20,000, every other") << 20'000 << true;
    QTest::newRow("100,000, all") << 100'000 << false;
}

void BenchmarkHistory::refreshingLargeSelection()
{
    QFETCH(const int, count);
    QFETCH(const bool, everyOther);
    const TestRepository repository = Fixtures::large(count);
    AppDriver app({repository.path()});
    QTRY_VERIFY(app.find<QTreeView>(u"revisionGrid"_s));
    auto *grid = app.find<QTreeView>(u"revisionGrid"_s);
    const int rows = count + 2; // Two are for uncommitted work.
    QTRY_COMPARE_WITH_TIMEOUT(grid->model()->rowCount(), rows, 60'000);
    if (everyOther) {
        QItemSelection selection;
        for (int row = 0; row < rows; row += 2) {
            selection.append(QItemSelectionRange(grid->model()->index(row, 0)));
        }
        grid->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    } else {
        app.press(QKeySequence::SelectAll);
    }
    const auto selected = [grid] {
        qsizetype selected = 0;
        for (const QItemSelectionRange &range : grid->selectionModel()->selection()) {
            selected += range.height();
        }
        return selected;
    };
    const qsizetype expected = everyOther ? rows / 2 : rows;
    QCOMPARE(selected(), expected);
    QCoreApplication::processEvents(); // What the selection itself sets off.

    const QSignalSpy replaced(grid->model(), &QAbstractItemModel::modelReset);
    qint64 longestGap = 0;
    QElapsedTimer timer;
    timer.start();
    QElapsedTimer gap;
    gap.start();
    QTimer tick;
    connect(&tick, &QTimer::timeout, &tick, [&] {
        longestGap = std::max(longestGap, gap.restart());
    });
    tick.start(1);
    app.press(Qt::Key_F5);
    while ((replaced.isEmpty() || grid->model()->rowCount() < rows) && timer.elapsed() < 280'000) {
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
    }
    grid->viewport()->repaint();
    longestGap = std::max(longestGap, gap.elapsed());
    qInfo("Refreshed after %lld ms, longest freeze %lld ms; %s build, load average %s", timer.elapsed(), longestGap, buildKind, loadAverage().constData());
    QCOMPARE(selected(), expected);
}

APP_TEST_MAIN(BenchmarkHistory)
#include "benchmark_history.moc"
