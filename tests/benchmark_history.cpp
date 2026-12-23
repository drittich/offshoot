#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QScrollBar>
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
};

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
        QFile loadFile(u"/proc/loadavg"_s);
        const QByteArray load = loadFile.open(QIODevice::ReadOnly) ? loadFile.readAll().simplified() : QByteArray("unknown");
        qInfo("Run %d: first rows %lld ms, all %d rows %lld ms; while loading, %lld frames, median %lld ms, longest %lld ms; load average %s",
              run,
              firstRows,
              count,
              allRows,
              qint64(frames.size()),
              frames.isEmpty() ? 0 : frames[frames.size() / 2],
              frames.isEmpty() ? 0 : frames.last(),
              load.constData());
        QVERIFY2(firstRows < 1000, "The first rows took longer than the one-second target");
    }
}

APP_TEST_MAIN(BenchmarkHistory)
#include "benchmark_history.moc"
