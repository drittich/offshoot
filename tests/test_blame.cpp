#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractButton>
#include <QApplication>
#include <QContextMenuEvent>
#include <QFile>
#include <QHelpEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolTip>
#include <QTreeView>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

using namespace Qt::StringLiterals;

namespace
{
const QString alice = u"Alice <alice@example.com>"_s;
const QString bob = u"Bob <bob@example.com>"_s;

/// Goes to a commit's changes and clicks a file there, found by part of what a screen reader says for it.
void selectChangedFile(const AppDriver &app, const QString &subject, const QString &file, Qt::MouseButton button = Qt::LeftButton)
{
    QTRY_VERIFY(!app.selectedSubjects().isEmpty() || !app.selectedWorkingRows().isEmpty());
    app.clickCommit(subject);
    app.press(Qt::CTRL | Qt::Key_3);
    auto *list = app.find<QTreeWidget>(u"fileList"_s);
    QVERIFY(list);
    const auto findItem = [list, &file]() -> QTreeWidgetItem * {
        for (QTreeWidgetItemIterator it(list, QTreeWidgetItemIterator::NotHidden); *it; ++it) {
            if ((*it)->data(0, Qt::AccessibleTextRole).toString().contains(file)) {
                return *it;
            }
        }
        return nullptr;
    };
    QTRY_VERIFY(findItem());
    const QPoint position = list->visualItemRect(findItem()).center();
    QTest::mouseClick(list->viewport(), button, {}, position);
    if (button == Qt::RightButton) {
        QContextMenuEvent event(QContextMenuEvent::Mouse, position, list->viewport()->mapToGlobal(position));
        QApplication::sendEvent(list->viewport(), &event);
    }
}

void waitForWindow(const AppDriver &app)
{
    QTRY_VERIFY(app.shows(u"fileHistoryWindow"_s));
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"fileHistoryWindow"_s)));
}

void openBlame(const AppDriver &app, const QString &subject, const QString &file)
{
    selectChangedFile(app, subject, file);
    app.press(Qt::Key_B);
    waitForWindow(app);
}

/// The text in the Blame tab, or null while it shows something else.
QPlainTextEdit *blameText(const AppDriver &app)
{
    auto *view = app.find(u"blameView"_s);
    return view ? view->findChild<QPlainTextEdit *>(u"diffText"_s) : nullptr;
}

QString text(const AppDriver &app)
{
    const auto *view = blameText(app);
    return view && view->isVisible() ? view->toPlainText() : QString();
}

QString notice(const AppDriver &app)
{
    const auto *view = app.find(u"blameView"_s);
    const auto *label = view ? view->findChild<QLabel *>(u"diffNotice"_s) : nullptr;
    return label && label->isVisible() ? label->text() : QString();
}

/// Which file and revision the Blame tab says it is about.
QString blamed(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"blamedRevision"_s);
    return label ? label->text() : QString();
}

/// What a screen reader says about a line, after putting the cursor on it. Lines count from 1.
QString line(const AppDriver &app, int number)
{
    auto *view = blameText(app);
    if (!view || !view->isVisible() || number > view->blockCount()) {
        return {};
    }
    view->setTextCursor(QTextCursor(view->document()->findBlockByNumber(number - 1)));
    return view->accessibleDescription();
}

/// The line that the cursor is on.
int currentLine(const AppDriver &app)
{
    const auto *view = blameText(app);
    return view ? view->textCursor().blockNumber() + 1 : 0;
}

QPoint positionOf(const AppDriver &app, int number)
{
    line(app, number);
    return blameText(app)->cursorRect().center();
}

/// Right-clicks a line of the text.
void openLineMenu(const AppDriver &app, int number)
{
    const QPoint position = positionOf(app, number);
    QWidget *viewport = blameText(app)->viewport();
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, viewport->mapToGlobal(position));
    QApplication::sendEvent(viewport, &event);
}

void closeMenu(const AppDriver &app, const QString &menu)
{
    QTest::keyClick(app.find(menu), Qt::Key_Escape);
    QVERIFY(!app.shows(menu));
}

/// Lines that only this file has, with one of them replaced.
QByteArray lines(int changed = 0, const QByteArray &replacement = {})
{
    QByteArray content;
    for (int i = 1; i <= 12; ++i) {
        content += (i == changed ? replacement : "line number " + QByteArray::number(i)) + '\n';
    }
    return content;
}

/// Alice's "Create", then Bob's "Edit" of line 3.
TestRepository edited()
{
    TestRepository repository;
    repository.write(u"file"_s, lines());
    repository.commit(u"Create"_s, alice);
    repository.write(u"file"_s, lines(3, "changed"));
    repository.commit(u"Edit\n\nBecause it was wrong."_s, bob);
    return repository;
}
}

class TestBlame : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void showsWhoChangedEachLine();
    void contextMenuOpensBlame();
    void fileTreeOpensBlame();
    void hoveringShowsTheMessage();
    void lineLeadsToItsCommit();
    void previousRevisionIsFollowedAcrossRename();
    void previousRevisionOfRemovedAndAddedLines();
    void whitespaceCanBeIgnored();
    void movedAndCopiedLinesCanBeDetected();
    void optionsAreRemembered();
    void uncommittedLinesAreIdentified();
    void workingDirectoryCanBeChosen();
    void renamedInWorkingDirectory();
    void refreshReadsWorkingDirectoryAgain();
    void missingFromWorkingDirectory();
    void refreshDoesNotStopPreviousRevision();
    void eachCommitHasItsOwnBlame();
    void slowBlameIsStopped();
    void supersededBlameIsNotShown();
    void failureIsReported();
    void filesWithoutLines();
    void largeFileIsLoadedOnRequest();
    void unusualPathsWork_data();
    void unusualPathsWork();
    void otherTabsKeepTheirMenu();
};

void TestBlame::showsWhoChangedEachLine()
{
    const TestRepository repository = edited();
    AppDriver app({repository.path()});

    openBlame(app, u"Edit"_s, u"file"_s);

    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
    QCOMPARE(app.find<QTabWidget>(u"fileHistoryTabs"_s)->currentWidget(), app.find(u"blameView"_s));
    QVERIFY(text(app).startsWith(u"line number 1\nline number 2\nchanged\n"_s));
    QVERIFY(line(app, 3).contains(repository.id().first(7)));
    QVERIFY(line(app, 3).contains(QLocale().toString(QDate(2024, 1, 1), QLocale::ShortFormat)));
    QVERIFY(line(app, 2).contains(u"Alice"_s));
    QVERIFY(line(app, 4).contains(repository.id(u"HEAD~1"_s).first(7)));
}

void TestBlame::contextMenuOpensBlame()
{
    const TestRepository repository = edited();
    AppDriver app({repository.path()});
    selectChangedFile(app, u"Create"_s, u"file"_s, Qt::RightButton);

    app.choose(u"changedFileMenu"_s, u"Blame"_s);

    waitForWindow(app);
    QTRY_VERIFY(line(app, 3).contains(u"Alice"_s));
    QCOMPARE(app.selectedSubjects(), QStringList(u"Create"_s));
}

void TestBlame::fileTreeOpensBlame()
{
    TestRepository repository;
    repository.write(u"folder/file"_s, lines());
    repository.commit(u"Create"_s, alice);
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.press(Qt::CTRL | Qt::Key_4);
    auto *tree = app.find<QTreeView>(u"fileTree"_s);
    QTRY_VERIFY(tree->model()->rowCount() > 0);
    const QModelIndex folder = tree->model()->index(0, 0);
    tree->setCurrentIndex(folder);
    tree->setFocus();
    app.press(Qt::Key_B);
    QVERIFY(!app.shows(u"fileHistoryWindow"_s));

    tree->expand(folder);
    const QPoint position = tree->visualRect(tree->model()->index(0, 0, folder)).center();
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, position);
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, tree->viewport()->mapToGlobal(position));
    QApplication::sendEvent(tree->viewport(), &event);
    QVERIFY(app.enabledEntries(u"treeFileMenu"_s).contains(u"Blame"_s));
    closeMenu(app, u"treeFileMenu"_s);
    app.press(Qt::Key_B);

    waitForWindow(app);
    QTRY_VERIFY(line(app, 1).contains(u"Alice"_s));
}

void TestBlame::hoveringShowsTheMessage()
{
    const TestRepository repository = edited();
    AppDriver app({repository.path()});
    openBlame(app, u"Edit"_s, u"file"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
    const auto hover = [&app](QWidget *widget, const QPoint &position) {
        QHelpEvent event(QEvent::ToolTip, position, widget->mapToGlobal(position));
        QApplication::sendEvent(widget, &event);
        return QToolTip::text();
    };
    QPlainTextEdit *view = blameText(app);
    const QPoint third = positionOf(app, 3);
    const QPoint fourth = positionOf(app, 4);

    QVERIFY(hover(view->viewport(), third).contains(u"Because it was wrong."_s));
    QVERIFY(hover(view->viewport(), fourth).contains(u"Create"_s));
    // The names beside the text are in a widget of their own.
    const QPoint beside(5, view->viewport()->mapTo(view, third).y());
    QWidget *margin = view->childAt(beside);
    QVERIFY(margin && margin != view->viewport());
    QVERIFY(hover(margin, margin->mapFrom(view, beside)).contains(u"Because it was wrong."_s));
    QToolTip::hideText();
}

void TestBlame::lineLeadsToItsCommit()
{
    const TestRepository repository = edited();
    AppDriver app({repository.path()});
    openBlame(app, u"Edit"_s, u"file"_s);
    QTRY_VERIFY(line(app, 4).contains(u"Alice"_s));

    app.press(Qt::Key_Return);

    QTRY_COMPARE(QApplication::activeWindow(), app.window());
    QTRY_COMPARE(app.selectedSubjects(), QStringList(u"Create"_s));

    app.find(u"fileHistoryWindow"_s)->activateWindow();
    waitForWindow(app);
    openLineMenu(app, 3);
    app.choose(u"viewerMenu"_s, u"Show Commit in Main Window"_s);
    QTRY_COMPARE(QApplication::activeWindow(), app.window());
    QTRY_VERIFY(app.selectedSubjects().value(0).startsWith(u"Edit"_s));
}

void TestBlame::previousRevisionIsFollowedAcrossRename()
{
    TestRepository repository;
    repository.write(u"old"_s, lines());
    repository.commit(u"Create"_s, alice);
    repository.commit(u"Unrelated"_s);
    // Lines 3 to 12 move down by one, and line 7 changes: it is 8 from now on.
    std::filesystem::rename(repository.path(u"old"_s).toStdString(), repository.path(u"new"_s).toStdString());
    QByteArray content = lines(7, "changed");
    content.insert(content.indexOf("line number 3\n"), "inserted\n");
    repository.write(u"new"_s, content);
    repository.commit(u"Rename and edit"_s, bob);
    repository.write(u"new"_s, "first\nsecond\n" + content);
    repository.commit(u"Add to the top"_s);
    AppDriver app({repository.path()});
    openBlame(app, u"Add to the top"_s, u"new"_s);
    QTRY_VERIFY(line(app, 10).contains(u"Bob"_s));

    app.press(Qt::Key_B);

    QTRY_VERIFY(blamed(app).contains(u"old at commit "_s + repository.id(u"HEAD~2"_s).first(7)));
    QTRY_COMPARE(currentLine(app), 7);
    QTRY_VERIFY(line(app, 7).contains(u"Alice"_s));
    QCOMPARE(blameText(app)->toPlainText().section(u'\n', 6, 6), u"line number 7"_s);

    // It was there from the beginning.
    openLineMenu(app, 7);
    QVERIFY(app.disabledEntries(u"viewerMenu"_s).contains(u"Blame Previous Revision"_s));
    QVERIFY(app.enabledEntries(u"viewerMenu"_s).contains(u"Show Commit in Main Window"_s));
    closeMenu(app, u"viewerMenu"_s);

    app.press(Qt::ALT | Qt::Key_Left);
    QTRY_VERIFY(blamed(app).startsWith(u"new at commit"_s));
    QTRY_COMPARE(currentLine(app), 10);
    QTRY_VERIFY(line(app, 10).contains(u"Bob"_s));
    openLineMenu(app, 10);
    QVERIFY(app.enabledEntries(u"viewerMenu"_s).contains(u"Blame Previous Revision"_s));
    QVERIFY(app.disabledEntries(u"viewerMenu"_s).contains(u"Back"_s));
    closeMenu(app, u"viewerMenu"_s);
}

void TestBlame::previousRevisionOfRemovedAndAddedLines()
{
    TestRepository repository;
    repository.write(u"file"_s, lines());
    repository.commit(u"Create"_s, alice);
    // Line 2 goes, lines 5 and 6 become three others, and one is added at the end.
    repository.write(u"file"_s, lines().replace("line number 2\n", "").replace("line number 5\nline number 6\n", "x\ny\nz\n") + "end\n");
    repository.commit(u"Edit"_s, bob);
    AppDriver app({repository.path()});
    openBlame(app, u"Edit"_s, u"file"_s);
    // Each line there, and where the one before it was.
    for (const auto &[from, to] : {std::pair(4, 5), {5, 6}, {6, 6}, {13, 12}}) {
        QTRY_VERIFY(line(app, from).contains(u"Bob"_s));
        app.press(Qt::Key_B);
        QTRY_VERIFY(blamed(app).contains(repository.id(u"HEAD~1"_s).first(7)));
        QTRY_COMPARE(currentLine(app), to);
        app.press(Qt::ALT | Qt::Key_Left);
        QTRY_VERIFY(blamed(app).contains(repository.id().first(7)));
    }
}

void TestBlame::whitespaceCanBeIgnored()
{
    TestRepository repository;
    repository.write(u"file"_s, lines());
    repository.commit(u"Create"_s, alice);
    repository.write(u"file"_s, lines(3, "    line number 3"));
    repository.commit(u"Indent"_s, bob);
    AppDriver app({repository.path()});
    openBlame(app, u"Indent"_s, u"file"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Alice"_s));

    openLineMenu(app, 3);
    app.choose(u"viewerMenu"_s, u"Ignore Whitespace Changes"_s);

    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
    QVERIFY(line(app, 4).contains(u"Alice"_s));
}

void TestBlame::movedAndCopiedLinesCanBeDetected()
{
    const QByteArray moved = "a long line that is easy to recognise when it moves\nand another long one that follows it wherever it goes\n";
    const QByteArray copied = "this comes from the other file and is long enough to find\nas is this one, which was right below it over there\n";
    TestRepository repository;
    repository.write(u"file"_s, moved + lines());
    repository.write(u"other"_s, "start\n" + copied);
    repository.commit(u"Create"_s, alice);
    repository.write(u"file"_s, lines() + moved + copied);
    repository.write(u"other"_s, "start\n");
    repository.commit(u"Move"_s, bob);
    AppDriver app({repository.path()});
    openBlame(app, u"Move"_s, u"file"_s);
    QTRY_VERIFY(line(app, 13).contains(u"Bob"_s));
    QVERIFY(line(app, 15).contains(u"Bob"_s));

    openLineMenu(app, 13);
    app.choose(u"viewerMenu"_s, u"Detect Lines Moved within the File"_s);
    QTRY_VERIFY(line(app, 13).contains(u"Alice"_s));
    QVERIFY(line(app, 15).contains(u"Bob"_s));

    openLineMenu(app, 13);
    app.choose(u"viewerMenu"_s, u"Detect Lines Moved or Copied from Other Files"_s);
    QTRY_VERIFY(line(app, 15).contains(u"Alice"_s));
}

void TestBlame::optionsAreRemembered()
{
    TestRepository repository;
    repository.write(u"file"_s, lines());
    repository.commit(u"Create"_s, alice);
    repository.write(u"file"_s, lines(3, "    line number 3"));
    repository.commit(u"Indent"_s, bob);
    {
        AppDriver app({repository.path()});
        openBlame(app, u"Indent"_s, u"file"_s);
        QTRY_VERIFY(line(app, 3).contains(u"Alice"_s));
        openLineMenu(app, 3);
        app.choose(u"viewerMenu"_s, u"Ignore Whitespace Changes"_s);
        QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
    }
    AppDriver app({repository.path()});
    openBlame(app, u"Indent"_s, u"file"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
}

void TestBlame::uncommittedLinesAreIdentified()
{
    const TestRepository repository = edited();
    repository.write(u"file"_s, "new\n" + lines(3, "changed").replace("line number 6", "staged"));
    repository.git({u"add"_s, u"file"_s});
    repository.write(u"file"_s, "new\n" + lines(3, "changed").replace("line number 6", "staged").replace("line number 9", "not staged"));
    AppDriver app({repository.path()});

    openBlame(app, u"Working directory"_s, u"file"_s);

    QTRY_VERIFY(line(app, 1).contains(u"Not committed yet"_s));
    QVERIFY(blamed(app).contains(u"working directory"_s));
    QVERIFY(line(app, 7).contains(u"Not committed yet"_s));
    QVERIFY(line(app, 10).contains(u"Not committed yet"_s));
    QVERIFY(line(app, 4).contains(u"Bob"_s));
    QVERIFY(line(app, 5).contains(u"Alice"_s));

    openLineMenu(app, 10);
    QVERIFY(app.disabledEntries(u"viewerMenu"_s).contains(u"Show Commit in Main Window"_s));
    app.choose(u"viewerMenu"_s, u"Blame Previous Revision"_s);
    QTRY_VERIFY(blamed(app).contains(repository.id().first(7)));
    QTRY_COMPARE(currentLine(app), 9);
    QTRY_VERIFY(line(app, 9).contains(u"Alice"_s));
}

void TestBlame::workingDirectoryCanBeChosen()
{
    const TestRepository repository = edited();
    repository.write(u"file"_s, lines(3, "changed") + "new\n");
    AppDriver app({repository.path()});
    openBlame(app, u"Edit"_s, u"file"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
    const auto button = [&app]() -> QAbstractButton * {
        const auto buttons = app.find(u"blameView"_s)->findChildren<QAbstractButton *>();
        for (QAbstractButton *candidate : buttons) {
            if (candidate->text() == u"Working Directory"_s) {
                return candidate;
            }
        }
        return nullptr;
    };
    QVERIFY(button());
    QVERIFY(!button()->isChecked());

    QTest::mouseClick(button(), Qt::LeftButton);
    QTRY_VERIFY(line(app, 13).contains(u"Not committed yet"_s));
    QVERIFY(button()->isChecked());

    app.clickCommit(u"Create"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Alice"_s));
    QVERIFY(!button()->isChecked());
}

void TestBlame::renamedInWorkingDirectory()
{
    const TestRepository repository = edited();
    repository.git({u"mv"_s, u"file"_s, u"moved"_s});
    AppDriver app({repository.path()});

    openBlame(app, u"Commit index"_s, u"moved"_s);

    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
    QVERIFY(blamed(app).startsWith(u"moved in"_s));
}

void TestBlame::refreshReadsWorkingDirectoryAgain()
{
    const TestRepository repository = edited();
    repository.write(u"file"_s, lines(3, "changed") + "new\n");
    AppDriver app({repository.path()});
    openBlame(app, u"Working directory"_s, u"file"_s);
    QTRY_VERIFY(line(app, 13).contains(u"Not committed yet"_s));
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    line(app, 5);

    repository.write(u"file"_s, lines(3, "changed again"));
    app.press(Qt::Key_F5);

    QTRY_VERIFY(text(app).contains(u"changed again"_s));
    QCOMPARE(currentLine(app), 5);
    QTRY_VERIFY(line(app, 3).contains(u"Not committed yet"_s));
}

void TestBlame::missingFromWorkingDirectory()
{
    const TestRepository repository = edited();
    AppDriver app({repository.path()});
    openBlame(app, u"Edit"_s, u"file"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
    QVERIFY(QFile::remove(repository.path(u"file"_s)));

    const auto buttons = app.find(u"blameView"_s)->findChildren<QAbstractButton *>();
    const auto button = std::ranges::find(buttons, u"Working Directory"_s, &QAbstractButton::text);
    QTest::mouseClick(*button, Qt::LeftButton);

    QTRY_VERIFY(notice(app).contains(u"“file”"_s));
    QVERIFY(app.message().isEmpty());
}

void TestBlame::refreshDoesNotStopPreviousRevision()
{
    const TestRepository repository = edited();
    repository.write(u"file"_s, lines(3, "changed") + "new\n");
    AppDriver app({repository.path()});
    openBlame(app, u"Working directory"_s, u"file"_s);
    QTRY_VERIFY(line(app, 13).contains(u"Not committed yet"_s));

    app.press(Qt::Key_F5);
    app.press(Qt::Key_B);

    QTRY_VERIFY(blamed(app).contains(repository.id().first(7)));
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
}

void TestBlame::eachCommitHasItsOwnBlame()
{
    TestRepository repository;
    repository.write(u"old"_s, lines());
    repository.commit(u"Create"_s, alice);
    repository.write(u"old"_s, lines(3, "changed"));
    repository.git({u"add"_s, u"--all"_s});
    repository.git({u"mv"_s, u"old"_s, u"new"_s});
    repository.commit(u"Rename and edit"_s, bob);
    AppDriver app({repository.path()});
    openBlame(app, u"Rename and edit"_s, u"new"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));

    app.clickCommit(u"Create"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Alice"_s));
    QVERIFY(blamed(app).startsWith(u"old at"_s));
    QVERIFY(text(app).contains(u"line number 3"_s));

    // The place is kept while another tab is in front.
    line(app, 6);
    app.press(Qt::CTRL | Qt::Key_3);
    app.press(Qt::CTRL | Qt::Key_5);
    QCOMPARE(currentLine(app), 6);
    QCOMPARE(QApplication::focusWidget(), blameText(app));
}

/// Makes blame wait for as long as this exists: Git reads the list of commits to ignore from a pipe that stays empty.
class SlowBlame
{
public:
    explicit SlowBlame(const TestRepository &repository)
        : m_repository(repository)
        , m_pipe(repository.path(u".git/pipe"_s).toLocal8Bit())
    {
        QCOMPARE(mkfifo(m_pipe.constData(), 0600), 0);
        repository.git({u"config"_s, u"blame.ignoreRevsFile"_s, QString::fromLocal8Bit(m_pipe)});
    }

    /// Lets later ones run as usual.
    void end() const
    {
        m_repository.git({u"config"_s, u"--unset"_s, u"blame.ignoreRevsFile"_s});
    }

    /// Whether a blame is waiting. If so, this lets it go on.
    bool release() const
    {
        const int pipe = open(m_pipe.constData(), O_WRONLY | O_NONBLOCK);
        return pipe >= 0 && close(pipe) == 0;
    }

    static bool isGitRunning()
    {
        QFile children(u"/proc/self/task/%1/children"_s.arg(QCoreApplication::applicationPid()));
        return children.open(QIODevice::ReadOnly) && !children.readAll().trimmed().isEmpty();
    }

private:
    const TestRepository &m_repository;
    QByteArray m_pipe;
};

void TestBlame::slowBlameIsStopped()
{
    const TestRepository repository = edited();
    const SlowBlame slow(repository);
    AppDriver app({repository.path()});
    openBlame(app, u"Edit"_s, u"file"_s);
    // The text is there already.
    QTRY_VERIFY(app.shows(u"blameProgress"_s));
    QVERIFY(text(app).contains(u"changed"_s));
    QVERIFY(!line(app, 3).contains(u"Bob"_s));
    QVERIFY(SlowBlame::isGitRunning());

    app.press(Qt::CTRL | Qt::Key_2);
    QTRY_VERIFY_WITH_TIMEOUT(!SlowBlame::isGitRunning(), 3000);

    app.press(Qt::CTRL | Qt::Key_5);
    QTRY_VERIFY(app.shows(u"blameProgress"_s));
    QTRY_VERIFY(SlowBlame::isGitRunning());
    app.press(Qt::CTRL | Qt::Key_W);
    QTRY_VERIFY(!app.shows(u"fileHistoryWindow"_s));
    QTRY_VERIFY_WITH_TIMEOUT(!SlowBlame::isGitRunning(), 3000);
}

void TestBlame::supersededBlameIsNotShown()
{
    const TestRepository repository = edited();
    const SlowBlame slow(repository);
    AppDriver app({repository.path()});
    openBlame(app, u"Edit"_s, u"file"_s);
    QTRY_VERIFY(app.shows(u"blameProgress"_s));
    slow.end();

    app.clickCommit(u"Create"_s);
    slow.release();

    QTRY_VERIFY(line(app, 3).contains(u"Alice"_s));
    QTRY_VERIFY(!SlowBlame::isGitRunning());
    QVERIFY(line(app, 3).contains(u"Alice"_s));
    QVERIFY(!text(app).contains(u"changed"_s));
}

void TestBlame::failureIsReported()
{
    const TestRepository repository = edited();
    repository.git({u"config"_s, u"blame.ignoreRevsFile"_s, u"missing"_s});
    AppDriver app({repository.path()});

    openBlame(app, u"Edit"_s, u"file"_s);

    QTRY_VERIFY(app.message().contains(u"missing"_s));
    QVERIFY(text(app).contains(u"changed"_s));
    QVERIFY(!app.shows(u"blameProgress"_s));

    repository.git({u"config"_s, u"--unset"_s, u"blame.ignoreRevsFile"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
}

void TestBlame::filesWithoutLines()
{
    TestRepository repository;
    repository.write(u"changing"_s, "");
    repository.commit(u"Empty"_s);
    repository.write(u"changing"_s, QByteArray("a\0b", 3));
    repository.commit(u"Binary"_s);
    QVERIFY(QFile::remove(repository.path(u"changing"_s)));
    QVERIFY(QFile::link(u"target"_s, repository.path(u"changing"_s)));
    repository.commit(u"Link"_s);
    QVERIFY(QFile::remove(repository.path(u"changing"_s)));
    repository.commit(u"Delete"_s);
    AppDriver app({repository.path()});
    openBlame(app, u"Delete"_s, u"changing"_s);

    QTRY_COMPARE(notice(app), u"This commit deleted “changing”."_s);
    app.clickCommit(u"Link"_s);
    QTRY_COMPARE(notice(app), u"This is a symbolic link, which has no lines."_s);
    app.clickCommit(u"Binary"_s);
    QTRY_COMPARE(notice(app), u"This is a binary file."_s);
    app.clickCommit(u"Empty"_s);
    QTRY_COMPARE(notice(app), u"This file is empty."_s);
}

void TestBlame::largeFileIsLoadedOnRequest()
{
    TestRepository repository;
    repository.write(u"data"_s, QByteArray("a line of generated text\n").repeated(60'000));
    repository.commit(u"First"_s, alice);
    AppDriver app({repository.path()});
    openBlame(app, u"First"_s, u"data"_s);
    QTRY_COMPARE(notice(app), u"This file is large, so it is not shown automatically."_s);

    QTest::mouseClick(app.find<QAbstractButton>(u"loadDiff"_s), Qt::LeftButton);

    QTRY_VERIFY(line(app, 60'000).contains(u"Alice"_s));
}

void TestBlame::unusualPathsWork_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<QString>("shown");
    QTest::newRow("spaces") << QByteArray(" two  words ") << u" two  words "_s;
    QTest::newRow("newline") << QByteArray("two\nlines") << u"two\\nlines"_s;
    QTest::newRow("invalid UTF-8") << QByteArray("caf\xe9 \xe9") << u"caf\\xe9 \\xe9"_s;
    QTest::newRow("pathspec magic") << QByteArray(":(exclude)x") << u":(exclude)x"_s;
    QTest::newRow("option") << QByteArray("--stat") << u"--stat"_s;
    QTest::newRow("quotes") << QByteArray("\"a\"\\") << u"\"a\"\\"_s;
    QTest::newRow("control character") << QByteArray("a\x01\x7f") << u"a\\x01\\x7f"_s;
}

void TestBlame::unusualPathsWork()
{
    QFETCH(const QByteArray, path);
    QFETCH(const QString, shown);
    TestRepository repository;
    const std::string file = repository.path().toStdString() + '/' + path.toStdString();
    std::ofstream(file) << lines().toStdString();
    repository.commit(u"First"_s, alice);
    std::ofstream(file) << lines(3, "changed").toStdString();
    repository.commit(u"Second"_s, bob);
    std::ofstream(file) << lines(3, "changed").toStdString() << "new\n";
    AppDriver app({repository.path()});
    openBlame(app, u"Second"_s, shown);
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));

    app.press(Qt::Key_B);
    QTRY_VERIFY(blamed(app).startsWith(shown + u" at commit "_s + repository.id(u"HEAD~1"_s).first(7)));
    QTRY_VERIFY(line(app, 3).contains(u"Alice"_s));
    app.press(Qt::CTRL | Qt::Key_W);
    QTRY_VERIFY(!app.shows(u"fileHistoryWindow"_s));

    app.window()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.window()));
    openBlame(app, u"Working directory"_s, shown);
    QTRY_VERIFY(line(app, 13).contains(u"Not committed yet"_s));
    app.press(Qt::Key_B);
    QTRY_VERIFY(blamed(app).startsWith(shown + u" at commit "_s + repository.id().first(7)));
    QTRY_COMPARE(currentLine(app), 12);
}

void TestBlame::otherTabsKeepTheirMenu()
{
    const TestRepository repository = edited();
    AppDriver app({repository.path()});
    openBlame(app, u"Edit"_s, u"file"_s);
    QTRY_VERIFY(line(app, 3).contains(u"Bob"_s));
    openLineMenu(app, 3);
    QVERIFY(app.enabledEntries(u"viewerMenu"_s).contains(u"Select All"_s));
    closeMenu(app, u"viewerMenu"_s);

    app.press(Qt::CTRL | Qt::Key_4);
    auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    QTRY_VERIFY(view->toPlainText().contains(u"changed"_s));
    QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(5, 5), view->viewport()->mapToGlobal(QPoint(5, 5)));
    QApplication::sendEvent(view->viewport(), &event);

    QVERIFY(app.enabledEntries(u"viewerMenu"_s).contains(u"Select All"_s));
    QVERIFY(!(app.enabledEntries(u"viewerMenu"_s) + app.disabledEntries(u"viewerMenu"_s)).contains(u"Blame Previous Revision"_s));
}

APP_TEST_MAIN(TestBlame)
#include "test_blame.moc"
