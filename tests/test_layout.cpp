#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QAction>
#include <QApplication>
#include <QSplitter>
#include <QSplitterHandle>

using namespace Qt::StringLiterals;

namespace
{
QRect areaOf(const AppDriver &app, const QString &objectName)
{
    const QWidget *widget = app.find(objectName);
    return widget ? QRect(widget->mapTo(app.window(), QPoint()), widget->size()) : QRect();
}

/// Drags the border after a splitter's first panel, as a user would with the mouse.
void dragBorder(const AppDriver &app, const QString &splitterName, QPoint distance)
{
    auto *splitter = app.find<QSplitter>(splitterName);
    QVERIFY(splitter);
    QSplitterHandle *handle = splitter->handle(1);
    const QPoint start = handle->rect().center();
    QTest::mousePress(handle, Qt::LeftButton, {}, start);
    QTest::mouseMove(handle, start + distance);
    // The handle has moved along, so the release is at the same place within it.
    QTest::mouseRelease(handle, Qt::LeftButton, {}, start);
}

bool hasFocusInside(const AppDriver &app, const QString &objectName)
{
    const QWidget *panel = app.find(objectName);
    const QWidget *focused = QApplication::focusWidget();
    return panel && focused && (panel == focused || panel->isAncestorOf(focused));
}
}

class TestLayout : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void panelsAreInTheirFamiliarPlaces();
    void panelSizesAreRemembered();
    void windowSizeIsRemembered();
    void leftPanelCanBeHidden();
    void leftPanelKeepsItsSizeWhileHidden();
    void focusKeysReachEachPanel();
    void focusingAHiddenLeftPanelShowsIt();
    void layoutCommandsNeedARepository();
};

void TestLayout::init()
{
    // Each test starts as if the application had never run.
    const auto config = KSharedConfig::openConfig();
    const QStringList groups = config->groupList();
    for (const QString &group : groups) {
        config->deleteGroup(group);
    }
}

void TestLayout::panelsAreInTheirFamiliarPlaces()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);

    const QRect left = areaOf(app, u"leftPanel"_s);
    const QRect grid = areaOf(app, u"revisionGrid"_s);
    const QRect tabs = areaOf(app, u"detailTabs"_s);
    QVERIFY(left.isValid() && grid.isValid() && tabs.isValid());
    QVERIFY(left.right() < grid.left());
    QVERIFY(left.right() < tabs.left());
    QVERIFY(grid.bottom() < tabs.top());
    QVERIFY(grid.width() > left.width());
}

void TestLayout::panelSizesAreRemembered()
{
    const TestRepository repository = Fixtures::linear();
    QRect left;
    QRect grid;
    {
        AppDriver app({repository.path()});
        QTRY_COMPARE(app.subjects().size(), 3);
        const QRect leftBefore = areaOf(app, u"leftPanel"_s);
        const QRect gridBefore = areaOf(app, u"revisionGrid"_s);

        dragBorder(app, u"mainSplitter"_s, {60, 0});
        dragBorder(app, u"detailSplitter"_s, {0, -50});

        left = areaOf(app, u"leftPanel"_s);
        grid = areaOf(app, u"revisionGrid"_s);
        QCOMPARE(left.width(), leftBefore.width() + 60);
        QCOMPARE(grid.height(), gridBefore.height() - 50);
    }

    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    QTRY_COMPARE(areaOf(app, u"leftPanel"_s).width(), left.width());
    QCOMPARE(areaOf(app, u"revisionGrid"_s).height(), grid.height());
}

void TestLayout::windowSizeIsRemembered()
{
    QSize size;
    {
        AppDriver app;
        size = app.window()->size() - QSize(130, 90);
        app.window()->resize(size);
        QTRY_COMPARE(app.window()->size(), size);
        app.window()->close();
    }
    AppDriver app;
    QTRY_COMPARE(app.window()->size(), size);
}

void TestLayout::leftPanelCanBeHidden()
{
    const TestRepository repository = Fixtures::linear();
    {
        AppDriver app({repository.path()});
        QTRY_VERIFY(app.shows(u"leftPanel"_s));
        const QAction *item = app.menuItem(u"View"_s, u"Show Left Panel"_s);
        QVERIFY(item);
        QVERIFY(item->isChecked());

        app.press(Qt::CTRL | Qt::ALT | Qt::Key_C);

        QVERIFY(!app.shows(u"leftPanel"_s));
        QVERIFY(!item->isChecked());
    }
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    QVERIFY(!app.shows(u"leftPanel"_s));
    QVERIFY(!app.menuItem(u"View"_s, u"Show Left Panel"_s)->isChecked());

    app.press(Qt::CTRL | Qt::ALT | Qt::Key_C);

    QVERIFY(app.shows(u"leftPanel"_s));
}

void TestLayout::leftPanelKeepsItsSizeWhileHidden()
{
    const TestRepository repository = Fixtures::linear();
    int width = 0;
    {
        AppDriver app({repository.path()});
        QTRY_COMPARE(app.subjects().size(), 3);
        dragBorder(app, u"mainSplitter"_s, {70, 0});
        width = areaOf(app, u"leftPanel"_s).width();
        app.press(Qt::CTRL | Qt::ALT | Qt::Key_C);
    }
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);

    app.press(Qt::CTRL | Qt::ALT | Qt::Key_C);

    QTRY_COMPARE(areaOf(app, u"leftPanel"_s).width(), width);
}

void TestLayout::focusKeysReachEachPanel()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    QVERIFY(hasFocusInside(app, u"revisionGrid"_s));

    app.press(Qt::CTRL | Qt::Key_0);
    QVERIFY(hasFocusInside(app, u"leftPanel"_s));
    app.press(Qt::CTRL | Qt::Key_2);
    QVERIFY(hasFocusInside(app, u"commitView"_s));
    app.press(Qt::CTRL | Qt::Key_1);
    QVERIFY(hasFocusInside(app, u"revisionGrid"_s));
}

void TestLayout::focusingAHiddenLeftPanelShowsIt()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    app.press(Qt::CTRL | Qt::ALT | Qt::Key_C);
    QVERIFY(!app.shows(u"leftPanel"_s));

    app.press(Qt::CTRL | Qt::Key_0);

    QVERIFY(hasFocusInside(app, u"leftPanel"_s));
    QVERIFY(app.menuItem(u"View"_s, u"Show Left Panel"_s)->isChecked());
}

void TestLayout::layoutCommandsNeedARepository()
{
    AppDriver app;

    QVERIFY(!app.shows(u"leftPanel"_s));
    QVERIFY(!app.menuItem(u"View"_s, u"Show Left Panel"_s)->isEnabled());
    QVERIFY(!app.menuItem(u"Navigate"_s, u"Go to Commits"_s)->isEnabled());
}

APP_TEST_MAIN(TestLayout)
#include "test_layout.moc"
