#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>
#include <QTimer>

class TestClosing : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void closingTheWindowEndsTheProgram()
    {
        const TestRepository repository = Fixtures::linear();
        AppDriver app({repository.path()});
        QTRY_COMPARE(app.subjects().size(), 3);

        constexpr int stillRunning = 1;
        QTimer deadline;
        deadline.setSingleShot(true);
        connect(&deadline, &QTimer::timeout, qApp, [] {
            QCoreApplication::exit(stillRunning);
        });
        deadline.start(5000);
        QTimer::singleShot(0, qApp, [] {
            QApplication::activeWindow()->close();
        });
        QCOMPARE(QApplication::exec(), 0);
    }
};

APP_TEST_MAIN(TestClosing)
#include "test_closing.moc"
