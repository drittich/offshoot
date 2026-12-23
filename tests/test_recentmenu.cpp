#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QMenu>
#include <QToolButton>

using namespace Qt::StringLiterals;

namespace
{
TestRepository repositoryCalled(const QString &name)
{
    TestRepository repository(name);
    repository.commit(u"Work on "_s + name);
    return repository;
}

QAction *submenuItem(const AppDriver &app)
{
    return app.menuItem(u"Repository"_s, u"Recent Repositories"_s);
}

/// Opens the submenu. Close it again by choosing an entry or with closeMenu().
QMenu *openMenu(const AppDriver &app)
{
    const QAction *item = submenuItem(app);
    if (!item || !item->isEnabled() || !item->menu()) {
        return nullptr;
    }
    item->menu()->popup(app.window()->mapToGlobal(QPoint(0, 0)));
    return item->menu();
}

/// The submenu's entries as the user reads them; empty when it can't be opened.
QStringList entries(const AppDriver &app)
{
    QStringList texts;
    if (QMenu *menu = openMenu(app)) {
        const QList<QAction *> actions = menu->actions();
        for (const QAction *action : actions) {
            texts << KLocalizedString::removeAcceleratorMarker(action->text());
        }
        menu->close();
    }
    return texts;
}

void choose(const AppDriver &app, int entry)
{
    QMenu *menu = openMenu(app);
    QVERIFY(menu);
    QVERIFY(entry < menu->actions().size());
    QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(menu->actions().at(entry)).center());
}

void open(const AppDriver &app, const TestRepository &repository, const QString &name)
{
    app.openWithPicker(repository.path());
    QTRY_COMPARE(app.title(), name + u" (main)"_s);
}

QString entryFor(const TestRepository &repository, const QString &name)
{
    return name + u" ["_s + repository.path() + u']';
}
}

class TestRecentMenu : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void isDisabledWithNothingToSwitchTo();
    void listsTheOtherRepositoriesMostRecentFirst();
    void choosingAnEntrySwitchesToIt();
    void entriesShowNamesAndPathsLiterally();
    void missingRepositoryCanBeRemoved();
    void longListIsCutShort();
};

void TestRecentMenu::isDisabledWithNothingToSwitchTo()
{
    const TestRepository alpha = repositoryCalled(u"alpha"_s);
    AppDriver app;
    QVERIFY(submenuItem(app));
    QVERIFY(!submenuItem(app)->isEnabled());

    // The open repository is the only one known, so there is still nothing to choose.
    open(app, alpha, u"alpha"_s);
    QVERIFY(!submenuItem(app)->isEnabled());

    app.press(Qt::CTRL | Qt::Key_W);
    QVERIFY(submenuItem(app)->isEnabled());
}

void TestRecentMenu::listsTheOtherRepositoriesMostRecentFirst()
{
    const TestRepository alpha = repositoryCalled(u"alpha"_s);
    const TestRepository beta = repositoryCalled(u"beta"_s);
    const TestRepository gamma = repositoryCalled(u"gamma"_s);
    AppDriver app;
    open(app, alpha, u"alpha"_s);
    open(app, beta, u"beta"_s);
    open(app, gamma, u"gamma"_s);

    QCOMPARE(entries(app), QStringList({entryFor(beta, u"beta"_s), entryFor(alpha, u"alpha"_s)}));

    app.press(Qt::CTRL | Qt::Key_W);
    QCOMPARE(entries(app), QStringList({entryFor(gamma, u"gamma"_s), entryFor(beta, u"beta"_s), entryFor(alpha, u"alpha"_s)}));
}

void TestRecentMenu::choosingAnEntrySwitchesToIt()
{
    const TestRepository alpha = repositoryCalled(u"alpha"_s);
    const TestRepository beta = repositoryCalled(u"beta"_s);
    AppDriver app;
    open(app, alpha, u"alpha"_s);
    open(app, beta, u"beta"_s);

    choose(app, 0);

    QTRY_COMPARE(app.subjects(), QStringList({u"Work on alpha"_s}));
    QCOMPARE(app.title(), u"alpha (main)"_s);
    QCOMPARE(entries(app), QStringList({entryFor(beta, u"beta"_s)}));
}

void TestRecentMenu::entriesShowNamesAndPathsLiterally()
{
    // The paths tell two folders of the same name apart, and "&" isn't an accelerator.
    const TestRepository first = repositoryCalled(u"R&D"_s);
    TestRepository second = repositoryCalled(u"R&D"_s);
    second.commit(u"Only in the second"_s);
    AppDriver app;
    open(app, first, u"R&D"_s);
    // The title is the same for both, so wait for the commits.
    app.openWithPicker(second.path());
    QTRY_COMPARE(app.subjects().size(), 2);
    app.press(Qt::CTRL | Qt::Key_W);

    QCOMPARE(entries(app), QStringList({entryFor(second, u"R&D"_s), entryFor(first, u"R&D"_s)}));
}

void TestRecentMenu::missingRepositoryCanBeRemoved()
{
    const TestRepository gone = repositoryCalled(u"gone"_s);
    const TestRepository kept = repositoryCalled(u"kept"_s);
    AppDriver app;
    open(app, gone, u"gone"_s);
    open(app, kept, u"kept"_s);
    QTRY_COMPARE(app.subjects(), QStringList({u"Work on kept"_s}));
    QVERIFY(QDir(gone.path()).removeRecursively());

    choose(app, 0);

    QTRY_VERIFY(app.message().contains(gone.path()));
    QCOMPARE(app.subjects(), QStringList({u"Work on kept"_s}));
    QToolButton *remove = nullptr;
    const auto buttons = app.find(u"messageBanner"_s)->findChildren<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (KLocalizedString::removeAcceleratorMarker(button->text()) == u"Remove from List"_s) {
            remove = button;
        }
    }
    QVERIFY(remove);
    QTest::mouseClick(remove, Qt::LeftButton);

    QVERIFY(!submenuItem(app)->isEnabled());
    QCOMPARE(app.title(), u"kept (main)"_s);
}

void TestRecentMenu::longListIsCutShort()
{
    AppDriver app;
    for (int number = 1; number <= 12; ++number) {
        const QString name = u"project%1"_s.arg(number);
        open(app, repositoryCalled(name), name);
    }

    const QStringList shown = entries(app);

    QCOMPARE(shown.size(), 10);
    QVERIFY2(shown.first().startsWith(u"project11 "_s), qPrintable(shown.first()));
    QVERIFY2(shown.last().startsWith(u"project2 "_s), qPrintable(shown.last()));
}

APP_TEST_MAIN(TestRecentMenu)
#include "test_recentmenu.moc"
