#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFile>
#include <QMenu>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBrowser>

using namespace Qt::StringLiterals;

namespace
{
QString details(const AppDriver &app)
{
    const auto *view = app.find<QTextBrowser>(u"commitView"_s);
    return view ? view->toPlainText() : QString();
}

/// The text of the line, or table row, that starts with a label.
QString detail(const AppDriver &app, const QString &label)
{
    const QStringList lines = details(app).split(u'\n');
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (lines[i] == label) {
            return lines.value(i + 1);
        }
        if (lines[i].startsWith(label)) {
            return lines[i].sliced(label.size()).trimmed();
        }
    }
    return {};
}

/// Clicks the link showing exactly this text; false if there is none.
bool clickLink(const AppDriver &app, const QString &text)
{
    auto *view = app.find<QTextBrowser>(u"commitView"_s);
    for (QTextBlock block = view->document()->begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (fragment.charFormat().isAnchor() && fragment.text() == text) {
                QTextCursor cursor(view->document());
                cursor.setPosition(fragment.position() + 1);
                view->setTextCursor(cursor);
                view->ensureCursorVisible();
                QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, view->cursorRect().center());
                return true;
            }
        }
    }
    return false;
}

QStringList linkTexts(const AppDriver &app)
{
    QStringList texts;
    const auto *view = app.find<QTextBrowser>(u"commitView"_s);
    for (QTextBlock block = view ? view->document()->begin() : QTextBlock(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().charFormat().isAnchor()) {
                texts << it.fragment().text();
            }
        }
    }
    return texts;
}

/// Chooses an item of the open context menu, looking in its submenus too.
void chooseFromMenu(const AppDriver &app, const QString &menuName, const QString &text)
{
    auto *menu = app.find<QMenu>(menuName);
    QVERIFY2(menu, "The context menu did not open");
    const QList<QMenu *> menus = QList<QMenu *>{menu} + menu->findChildren<QMenu *>();
    QList<QAction *> actions;
    for (const QMenu *candidate : menus) {
        actions += candidate->actions();
    }
    for (qsizetype i = 0; i < actions.size(); ++i) { // The list grows meanwhile.
        if (const QMenu *submenu = actions.at(i)->menu()) {
            actions += submenu->actions();
        }
    }
    for (QAction *action : std::as_const(actions)) {
        if (action->text().remove(u'&') == text) {
            QVERIFY(action->isEnabled());
            menu->close();
            action->trigger();
            return;
        }
    }
    QFAIL(qPrintable(u"The menu has no item "_s + text));
}
}

class TestCommitDetails : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void openUrl(const QUrl &url)
    {
        m_openedUrls << url;
    }

private Q_SLOTS:
    void checkedOutCommitIsShownFirst();
    void showsTheFullRecord();
    void committerIsShownOnlyWhenDifferent();
    void messageIsShownLiterally();
    void parentsAndChildrenAreLinks();
    void linkWorksWhileAnotherCommitIsFarAway();
    void webAddressesOpenInTheBrowser();
    void showsContainingBranchesAndTags();
    void showsTheNearestTag();
    void slowReadsDoNotDelayTheDetails();
    void quickMovesNeverShowTheWrongCommit();
    void severalSelectedShowsTheLatest();
    void copiesFromTheGrid_data();
    void copiesFromTheGrid();
    void copiesFromTheTab();
    void gridMarksMessagesWithABody();
    void refreshKeepsTheSelectedCommit();
    void anotherRepositoryReplacesTheDetails();
    void emptyRepositoryHasNoDetails();

private:
    QList<QUrl> m_openedUrls;
};

void TestCommitDetails::checkedOutCommitIsShownFirst()
{
    const TestRepository repository = Fixtures::detachedHead();

    AppDriver app({repository.path()});

    QTRY_COMPARE(detail(app, u"Commit hash:"_s), repository.id());
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
}

void TestCommitDetails::showsTheFullRecord()
{
    TestRepository repository;
    repository.commit(u"First"_s);
    repository.git({u"commit"_s,
                    u"--quiet"_s,
                    u"--allow-empty"_s,
                    u"--author=Zoë Ångström <zoe@example.com>"_s,
                    u"--date=2023-05-06T07:08:09Z"_s,
                    u"--message=Subject line\n\nA body.\n\n    indented 日本"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(detail(app, u"Author:"_s), u"Zoë Ångström <zoe@example.com>"_s);
    QCOMPARE(detail(app, u"Committer:"_s), u"Test User <test@example.com>"_s);
    const QString authorDate = detail(app, u"Author date:"_s);
    QVERIFY2(authorDate.contains(u"2023"_s) && authorDate.contains(u"7:08:09"_s), qPrintable(authorDate));
    const QString commitDate = detail(app, u"Commit date:"_s);
    QVERIFY2(commitDate.contains(u"2024"_s) && commitDate.contains(u"12:01:00"_s), qPrintable(commitDate));
    QCOMPARE(detail(app, u"Commit hash:"_s), repository.id());
    QVERIFY2(details(app).contains(u"Subject line\n\nA body.\n\n    indented 日本"_s), qPrintable(details(app)));
}

void TestCommitDetails::committerIsShownOnlyWhenDifferent()
{
    const TestRepository repository = Fixtures::linear();

    AppDriver app({repository.path()});

    QTRY_COMPARE(detail(app, u"Author:"_s), u"Test User <test@example.com>"_s);
    QVERIFY(!details(app).contains(u"Committer:"_s));
    QVERIFY(details(app).contains(u"Commit date:"_s));
}

void TestCommitDetails::messageIsShownLiterally()
{
    const TestRepository repository;
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=Use <b>bold</b> & &amp;\n\n<img src=x> <a href=\"y\">z</a>"_s});

    AppDriver app({repository.path()});

    QTRY_VERIFY(details(app).contains(u"Use <b>bold</b> & &amp;\n\n<img src=x> <a href=\"y\">z</a>"_s));
}

void TestCommitDetails::parentsAndChildrenAreLinks()
{
    const TestRepository repository = Fixtures::merged();
    const QString mainWork = repository.id(u"HEAD^1"_s).first(7);
    const QString featureWork = repository.id(u"HEAD^2"_s).first(7);
    AppDriver app({repository.path()});
    QTRY_COMPARE(detail(app, u"Parents:"_s), mainWork + u", "_s + featureWork);
    QVERIFY(!details(app).contains(u"Child"_s));

    QVERIFY(clickLink(app, featureWork));

    QCOMPARE(app.selectedSubjects(), QStringList({u"Feature work"_s}));
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), repository.id(u"HEAD^2"_s));
    QCOMPARE(detail(app, u"Child:"_s), repository.id().first(7));

    QVERIFY(clickLink(app, detail(app, u"Parent:"_s)));
    QCOMPARE(app.selectedSubjects(), QStringList({u"Base"_s}));
    QStringList children = detail(app, u"Children:"_s).split(u", "_s);
    children.sort();
    QStringList expected{mainWork, featureWork};
    expected.sort();
    QCOMPARE(children, expected);
    QVERIFY(!details(app).contains(u"Parent"_s));

    QVERIFY(clickLink(app, mainWork));
    QCOMPARE(app.selectedSubjects(), QStringList({u"Main work"_s}));
}

void TestCommitDetails::linkWorksWhileAnotherCommitIsFarAway()
{
    // The parent of the first commit shown is at the far end of the history.
    TestRepository repository = Fixtures::linear(60);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"old"_s, repository.id(u"HEAD~59"_s)});
    repository.commit(u"From long ago"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), repository.id());

    QVERIFY(clickLink(app, repository.id(u"HEAD~1"_s).first(7)));

    // The far end of the history may still be loading.
    QTRY_COMPARE(app.selectedSubjects(), QStringList({u"Commit 1"_s}));
    const auto *grid = app.find<QAbstractItemView>(u"revisionGrid"_s);
    QTRY_VERIFY(grid->viewport()->rect().contains(grid->visualRect(grid->currentIndex()).center()));
}

void TestCommitDetails::webAddressesOpenInTheBrowser()
{
    QDesktopServices::setUrlHandler(u"https"_s, this, "openUrl");
    const auto restore = qScopeGuard([] {
        QDesktopServices::unsetUrlHandler(u"https"_s);
    });
    const TestRepository repository;
    repository.git({u"commit"_s,
                    u"--quiet"_s,
                    u"--allow-empty"_s,
                    u"--message=Fix it\n\nSee https://example.com/issues?id=1&x=2. And (https://example.com/a_(b)), not file:///etc/passwd"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(linkTexts(app), QStringList({u"https://example.com/issues?id=1&x=2"_s, u"https://example.com/a_(b)"_s}));

    QVERIFY(clickLink(app, u"https://example.com/issues?id=1&x=2"_s));

    QCOMPARE(m_openedUrls, QList<QUrl>({QUrl(u"https://example.com/issues?id=1&x=2"_s)}));
    QCOMPARE(detail(app, u"Commit hash:"_s), repository.id());
}

void TestCommitDetails::showsContainingBranchesAndTags()
{
    const TestRepository repository = Fixtures::merged();
    repository.git({u"tag"_s, u"v1"_s, u"feature"_s});
    repository.git({u"tag"_s, u"--annotate"_s, u"--message=Two"_s, u"v2"_s, u"main"_s});
    repository.git({u"update-ref"_s, u"refs/remotes/origin/main"_s, u"main"_s});
    repository.git({u"symbolic-ref"_s, u"refs/remotes/origin/HEAD"_s, u"refs/remotes/origin/main"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(detail(app, u"Contained in branches:"_s), u"main, origin/main"_s);
    QCOMPARE(detail(app, u"Contained in tags:"_s), u"v2"_s);

    app.clickCommit(u"Feature work"_s);
    QTRY_COMPARE(detail(app, u"Contained in branches:"_s), u"feature, main, origin/main"_s);
    QCOMPARE(detail(app, u"Contained in tags:"_s), u"v1, v2"_s);

    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=Nowhere"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.subjects().size(), 5);
    app.clickCommit(u"Nowhere"_s);
    QTRY_VERIFY(details(app).contains(u"Contained in no branch"_s));
    QVERIFY(details(app).contains(u"Contained in no tag"_s));
}

void TestCommitDetails::showsTheNearestTag()
{
    const TestRepository repository = Fixtures::linear(4);
    repository.git({u"tag"_s, u"old"_s, u"HEAD~3"_s});
    repository.git({u"tag"_s, u"release-1-gabc"_s, u"HEAD~2"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(detail(app, u"Derives from tag:"_s), u"release-1-gabc + 2 commits"_s);

    app.clickCommit(u"Commit 2"_s);
    QTRY_COMPARE(detail(app, u"Derives from tag:"_s), u"release-1-gabc"_s);

    repository.git({u"tag"_s, u"--delete"_s, u"old"_s, u"release-1-gabc"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(details(app).contains(u"Derives from no tag"_s));
}

void TestCommitDetails::slowReadsDoNotDelayTheDetails()
{
    // The real git, but searching refs waits until it is told to go on.
    const QString directory = newTemporaryDirectory();
    const QString realGit = QStandardPaths::findExecutable(u"git"_s);
    QFile script(directory + u"/git"_s);
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write(u"#!/bin/sh\ncase \" $* \" in *--contains*|*\" describe \"*) while [ ! -e '%1/go' ]; do sleep 0.02; done;; esac\nexec '%2' \"$@\"\n"_s
                     .arg(directory, realGit)
                     .toUtf8());
    script.close();
    script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QByteArray oldPath = qgetenv("PATH");
    const auto restore = qScopeGuard([&oldPath] {
        qputenv("PATH", oldPath);
    });
    const TestRepository repository = Fixtures::linear();
    qputenv("PATH", QByteArray(QFile::encodeName(directory) + ':' + oldPath));

    AppDriver app({repository.path()});

    QTRY_COMPARE(detail(app, u"Author:"_s), u"Test User <test@example.com>"_s);
    QVERIFY(!details(app).contains(u"Contained in"_s));
    QVERIFY(!details(app).contains(u"Derives from"_s));

    QFile go(directory + u"/go"_s);
    QVERIFY(go.open(QIODevice::WriteOnly));
    QTRY_COMPARE(detail(app, u"Contained in branches:"_s), u"main"_s);
    QTRY_VERIFY(details(app).contains(u"Derives from no tag"_s));
}

void TestCommitDetails::quickMovesNeverShowTheWrongCommit()
{
    const TestRepository repository = Fixtures::linear(30);
    AppDriver app({repository.path()});
    QTRY_VERIFY(details(app).contains(u"Contained in branches:"_s));
    auto *view = app.find<QTextBrowser>(u"commitView"_s);

    // Every text the user could see is checked against the row selected at that moment.
    QStringList wrong;
    connect(view, &QTextBrowser::textChanged, this, [&] {
        const QString text = details(app);
        const QStringList selected = app.selectedSubjects();
        if (!text.isEmpty() && (selected.size() != 1 || !text.contains(selected.first() + u'\n'))) {
            wrong << text;
        }
    });
    for (int step = 0; step < 29; ++step) {
        app.press(Qt::Key_Down);
        if (step % 4 == 0) {
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents); // Lets some reads get part of the way.
        }
        QVERIFY(details(app).contains(app.selectedSubjects().first() + u'\n'));
    }

    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 1"_s}));
    QTRY_VERIFY(details(app).contains(u"Contained in branches:"_s));
    QCOMPARE(detail(app, u"Commit hash:"_s), repository.id(u"HEAD~29"_s));
    QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u"\n---\n"_s)));
}

void TestCommitDetails::severalSelectedShowsTheLatest()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), repository.id());

    app.clickCommit(u"Commit 1"_s);
    app.clickCommit(u"Commit 2"_s, Qt::ControlModifier);

    QCOMPARE(app.selectedSubjects().size(), 2);
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), repository.id(u"HEAD~1"_s));

    app.clickCommit(u"Commit 2"_s, Qt::ControlModifier);

    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 1"_s}));
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), repository.id(u"HEAD~2"_s));
}

void TestCommitDetails::copiesFromTheGrid_data()
{
    QTest::addColumn<QString>("item");
    QTest::addColumn<QString>("expected");
    QTest::newRow("SHA") << u"Commit Hash"_s << QString();
    QTest::newRow("message") << u"Message"_s << u"Subject\n\nBody 1\nBody 2"_s;
    QTest::newRow("author") << u"Author"_s << u"Zoë <zoe@example.com>"_s;
    QTest::newRow("date") << u"Author Date"_s << u"2023"_s;
}

void TestCommitDetails::copiesFromTheGrid()
{
    QFETCH(QString, item);
    QFETCH(QString, expected);
    TestRepository repository;
    repository.git({u"commit"_s,
                    u"--quiet"_s,
                    u"--allow-empty"_s,
                    u"--author=Zoë <zoe@example.com>"_s,
                    u"--date=2023-05-06T07:08:09Z"_s,
                    u"--message=Subject\n\nBody 1\nBody 2\n"_s});
    repository.commit(u"Later"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), repository.id());
    QApplication::clipboard()->clear();

    app.openCommitMenu(u"Subject"_s);
    chooseFromMenu(app, u"commitMenu"_s, item);

    QTRY_VERIFY(!QApplication::clipboard()->text().isEmpty());
    const QString copied = QApplication::clipboard()->text();
    if (item == u"Commit Hash"_s) {
        QCOMPARE(copied, repository.id(u"HEAD~1"_s));
    } else if (item == u"Author Date"_s) {
        QVERIFY2(copied.contains(expected), qPrintable(copied));
        QTRY_COMPARE(detail(app, u"Author date:"_s), copied);
    } else {
        QCOMPARE(copied, expected);
    }
}

void TestCommitDetails::copiesFromTheTab()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), repository.id());
    QApplication::clipboard()->clear();
    auto *view = app.find<QTextBrowser>(u"commitView"_s);

    for (const auto &[item, expected] : {
             std::pair(u"Commit Hash"_s, repository.id()),
             std::pair(u"Message"_s, u"Commit 3"_s),
             std::pair(u"Author"_s, u"Test User <test@example.com>"_s),
             std::pair(u"Author Date"_s, detail(app, u"Author date:"_s)),
         }) {
        const QPoint position = view->viewport()->rect().center();
        QContextMenuEvent event(QContextMenuEvent::Mouse, position, view->viewport()->mapToGlobal(position));
        QApplication::sendEvent(view->viewport(), &event);
        chooseFromMenu(app, u"commitViewMenu"_s, item);
        QTRY_COMPARE(QApplication::clipboard()->text(), expected);
    }
}

void TestCommitDetails::gridMarksMessagesWithABody()
{
    TestRepository repository;
    repository.commit(u"Only a subject"_s);
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=With a body\n\nMore to read"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=With a short body\n\nx"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.subjects(), QStringList({u"With a short body"_s, u"With a body"_s, u"Only a subject"_s}));
    QCOMPARE(app.gridColumn(u"Body"_s), QStringList({u"…"_s, u"…"_s, QString()}));
}

void TestCommitDetails::refreshKeepsTheSelectedCommit()
{
    TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    app.clickCommit(u"Commit 2"_s);

    repository.commit(u"Commit 4"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects().size(), 4);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Commit 2"_s}));
    QCOMPARE(detail(app, u"Commit hash:"_s), repository.id(u"HEAD~2"_s));
}

void TestCommitDetails::anotherRepositoryReplacesTheDetails()
{
    const TestRepository first = Fixtures::linear();
    TestRepository second(u"second"_s);
    second.commit(u"Only commit"_s);
    AppDriver app({first.path()});
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), first.id());

    app.openWithPicker(second.path());

    QTRY_COMPARE(detail(app, u"Commit hash:"_s), second.id());
}

void TestCommitDetails::emptyRepositoryHasNoDetails()
{
    const TestRepository first = Fixtures::linear();
    const TestRepository empty = Fixtures::empty();
    AppDriver app({first.path()});
    QTRY_COMPARE(detail(app, u"Commit hash:"_s), first.id());

    app.openWithPicker(empty.path());

    QTRY_VERIFY(app.shows(u"emptyRepositoryMessage"_s));
    QCOMPARE(details(app), QString());
}

APP_TEST_MAIN(TestCommitDetails)
#include "test_commitdetails.moc"
