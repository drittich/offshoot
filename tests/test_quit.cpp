#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>
#include <QTimer>

class TestQuit : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void quitEndsTheProgram()
    {
        const TestRepository repository = Fixtures::linear();
        AppDriver app({repository.path()});
        QTRY_COMPARE(app.subjects().size(), 3);

        QTimer::singleShot(0, qApp, [&app] { app.press(Qt::CTRL | Qt::Key_Q); });
        constexpr int stillRunning = 1;
        QTimer::singleShot(10000, qApp, [] { QCoreApplication::exit(stillRunning); });
        QCOMPARE(QApplication::exec(), 0);
    }
};

APP_TEST_MAIN(TestQuit)
#include "test_quit.moc"
