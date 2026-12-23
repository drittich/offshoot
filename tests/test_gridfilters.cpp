#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QApplication>
#include <QLineEdit>
#include <QToolButton>

using namespace Qt::StringLiterals;

namespace
{
/// What the notice above the commits says about the filter, or empty when there is none.
QString filterNotice(const AppDriver &app)
{
    const auto *notice = app.find<KMessageWidget>(u"filterNotice"_s);
    return notice ? notice->text() : QString();
}

void clickButton(const AppDriver &app, const QString &banner, const QString &text)
{
    const auto *widget = app.find(banner);
    QVERIFY2(widget, qPrintable(banner));
    const auto buttons = widget->findChildren<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (button->isVisible() && KLocalizedString::removeAcceleratorMarker(button->text()) == text) {
            QTest::mouseClick(button, Qt::LeftButton);
            return;
        }
    }
    QFAIL(qPrintable(u"There is no button "_s + text));
}

/// Filters by message with the quick filter.
void quickFilter(const AppDriver &app, const QString &text)
{
    app.press(Qt::CTRL | Qt::Key_E);
    auto *field = app.find<QLineEdit>(u"quickFilter"_s);
    QVERIFY(field && field->hasFocus());
    QTest::keyClicks(field, text);
    QTest::keyClick(field, Qt::Key_Return);
}
}

class TestGridFilters : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void quickFilterNarrowsByMessage();
};

void TestGridFilters::quickFilterNarrowsByMessage()
{
    const TestRepository repository = Fixtures::merged();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects(), QStringList({u"Merge feature"_s, u"Feature work"_s, u"Main work"_s, u"Base"_s}));
    QCOMPARE(filterNotice(app), QString());

    quickFilter(app, u"WORK"_s);
    QTRY_COMPARE(app.subjects(), QStringList({u"Feature work"_s, u"Main work"_s}));
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: message contains “WORK”."_s);

    clickButton(app, u"filterNotice"_s, u"Clear Filter"_s);
    QTRY_COMPARE(app.subjects().size(), 4);
    QCOMPARE(filterNotice(app), QString());
    QCOMPARE(app.find<QLineEdit>(u"quickFilter"_s)->text(), QString());
}

APP_TEST_MAIN(TestGridFilters)
#include "test_gridfilters.moc"
