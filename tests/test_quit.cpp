#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>

class TestQuit : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void quitsWithoutCrashing()
    {
        const TestRepository repository = Fixtures::linear();
        {
            AppDriver app({repository.path()});
            QTRY_COMPARE(app.subjects().size(), 3);
            app.press(Qt::CTRL | Qt::Key_Q);
            QVERIFY(!app.shows(QStringLiteral("mainWindow")));
            // The event loop does this before main() destroys the window.
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }
};

APP_TEST_MAIN(TestQuit)
#include "test_quit.moc"
