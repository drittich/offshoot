#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAbstractButton>
#include <QApplication>
#include <QBuffer>
#include <QContextMenuEvent>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
/// The visible rows of the file list as a screen reader gives them, with files indented below their heading.
QStringList files(const AppDriver &app)
{
    QStringList rows;
    if (auto *list = app.find<QTreeWidget>(u"fileList"_s)) {
        for (QTreeWidgetItemIterator it(list, QTreeWidgetItemIterator::NotHidden); *it; ++it) {
            const QString text = (*it)->data(0, Qt::AccessibleTextRole).toString();
            rows << ((*it)->parent() ? u"  "_s : QString()) + (text.isEmpty() ? (*it)->text(0) : text);
        }
    }
    return rows;
}

void chooseFile(const AppDriver &app, const QString &text)
{
    auto *list = app.find<QTreeWidget>(u"fileList"_s);
    QVERIFY(list);
    for (QTreeWidgetItemIterator it(list, QTreeWidgetItemIterator::NotHidden); *it; ++it) {
        if ((*it)->data(0, Qt::AccessibleTextRole).toString().contains(text)) {
            list->scrollToItem(*it);
            QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(*it).center());
            return;
        }
    }
    QFAIL(qPrintable(u"The list has no file "_s + text));
}

/// The added and removed lines of the diff shown.
QStringList changedLines(const AppDriver &app)
{
    QStringList lines;
    if (const auto *view = app.find<QPlainTextEdit>(u"diffText"_s)) {
        const QStringList all = view->toPlainText().split(u'\n');
        const qsizetype hunk = all.indexOf(QRegularExpression(u"^@@ .*"_s));
        for (qsizetype i = hunk; i >= 0 && i < all.size(); ++i) {
            if (all[i].startsWith(u'+') || all[i].startsWith(u'-')) {
                lines << all[i];
            }
        }
    }
    return lines;
}

QString labelText(const AppDriver &app, const QString &name)
{
    const auto *label = app.find<QLabel>(name);
    return label ? label->text() : QString();
}

/// The two sides that the Diff tab names, base first. Empty strings if it names none.
QStringList sides(const AppDriver &app)
{
    return {labelText(app, u"comparisonBase"_s), labelText(app, u"comparisonTarget"_s)};
}

/// How the app names a commit.
QString nameOf(const TestRepository &repository, const QString &revision)
{
    return repository.git({u"log"_s, u"-1"_s, u"--format=%h %s"_s, revision});
}

void clickButton(const AppDriver &app, const QString &name)
{
    auto *button = app.find<QAbstractButton>(name);
    QVERIFY2(button, qPrintable(name));
    QTest::mouseClick(button, Qt::LeftButton);
}

/// "One" to "Four" on main. Each changes the only line of the file "story" to its own subject.
TestRepository story()
{
    TestRepository repository;
    for (const QString &subject : {u"One"_s, u"Two"_s, u"Three"_s, u"Four"_s}) {
        repository.write(u"story"_s, subject.toUtf8() + '\n');
        repository.git({u"add"_s, u"--all"_s});
        repository.git({u"commit"_s, u"--quiet"_s, u"--message"_s, subject});
    }
    return repository;
}

/// Opens the repository with the Diff tab in front and the focus in the grid.
void openDiffTab(const AppDriver &app)
{
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(!files(app).isEmpty());
    app.press(Qt::CTRL | Qt::Key_1);
}

/// The captions of the pictures shown: before, then after.
QStringList pictures(const AppDriver &app)
{
    return {labelText(app, u"captionBefore"_s), labelText(app, u"captionAfter"_s)};
}

void closeMenus()
{
    while (QWidget *popup = QApplication::activePopupWidget()) {
        popup->close();
    }
}

/// The text of the Commit tab.
QString shownCommit(const AppDriver &app)
{
    const auto *view = app.find<QTextBrowser>(u"commitView"_s);
    return view ? view->toPlainText() : QString();
}

/// The commits that the grid marks as the base.
QStringList markedBases(const AppDriver &app)
{
    QStringList marked;
    const QStringList subjects = app.subjects();
    for (const QString &subject : subjects) {
        if (app.commitIndex(subject).data(Qt::AccessibleTextRole).toString().contains(u"[comparison base]"_s)) {
            marked << subject;
        }
    }
    return marked;
}
}

class TestCompareCommits : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void firstSelectedIsTheBase_data();
    void firstSelectedIsTheBase();
    void swapShowsTheOtherDirection();
    void stopReturnsToOneCommit();
    void keyComparesWithTheWorkingDirectory();
    void bareRepositoryHasNoWorkingDirectoryToCompare();
    void uncommittedRowsCanBeCompared();
    void conflictsCanBeSwapped();
    void submodulesAreDescribedInBothDirections();
    void picturesFollowTheDirection();
    void markedBaseIsComparedWithTheSelection();
    void hiddenBaseCanStillBeCompared();
    void moreThanTwoAsksForFewer();
    void rangeStartsAtTheBase();
    void menuOffersWhatApplies();
    void keysActOnlyInTheirOwnPanel();
    void refreshKeepsTheComparison();
    void refreshKeepsTheOrderOfTheSelection();
    void anotherRepositoryForgetsTheBase();
};

void TestCompareCommits::firstSelectedIsTheBase_data()
{
    QTest::addColumn<QString>("first");
    QTest::addColumn<QString>("second");
    QTest::newRow("older first") << u"One"_s << u"Three"_s;
    QTest::newRow("newer first") << u"Three"_s << u"One"_s;
}

void TestCompareCommits::firstSelectedIsTheBase()
{
    QFETCH(const QString, first);
    QFETCH(const QString, second);
    const TestRepository repository = story();
    AppDriver app({repository.path()});
    openDiffTab(app);
    QCOMPARE(sides(app), QStringList({QString(), QString()}));

    app.clickCommit(first);
    app.clickCommit(second, Qt::ControlModifier);

    const QString base = nameOf(repository, u":/"_s + first);
    QTRY_COMPARE(sides(app), QStringList({base, nameOf(repository, u":/"_s + second)}));
    QTRY_COMPARE(files(app), QStringList({u"Diff with: "_s + base, u"  story, modified"_s}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-"_s + first, u"+"_s + second}));
}

void TestCompareCommits::swapShowsTheOtherDirection()
{
    const TestRepository repository = story();
    const QString one = nameOf(repository, u"HEAD~3"_s);
    const QString three = nameOf(repository, u"HEAD~1"_s);
    AppDriver app({repository.path()});
    openDiffTab(app);
    app.clickCommit(u"One"_s);
    app.clickCommit(u"Three"_s, Qt::ControlModifier);
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Three"_s}));

    clickButton(app, u"swapSides"_s);
    QTRY_COMPARE(sides(app), QStringList({three, one}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-Three"_s, u"+One"_s}));
    QCOMPARE(app.selectedSubjects(), QStringList({u"Three"_s, u"One"_s}));

    clickButton(app, u"swapSides"_s);
    QTRY_COMPARE(sides(app), QStringList({one, three}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Three"_s}));

    // A swap is over once something else is selected.
    clickButton(app, u"swapSides"_s);
    app.clickCommit(u"Two"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Two"_s}));
    QVERIFY(!app.shows(u"comparisonBase"_s));
    app.clickCommit(u"Four"_s, Qt::ControlModifier);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Two"_s, u"+Four"_s}));
}

void TestCompareCommits::stopReturnsToOneCommit()
{
    const TestRepository repository = story();
    AppDriver app({repository.path()});
    openDiffTab(app);

    app.clickCommit(u"Four"_s);
    app.clickCommit(u"Two"_s, Qt::ControlModifier);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Four"_s, u"+Two"_s}));
    clickButton(app, u"stopComparing"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Two"_s}));
    QCOMPARE(app.selectedSubjects(), QStringList{u"Two"_s});
    QVERIFY(!app.shows(u"comparisonBase"_s));

    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_D);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Two"_s, u"+Four"_s}));
    clickButton(app, u"stopComparing"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Two"_s}));
    QVERIFY(!app.shows(u"comparisonBase"_s));
}

void TestCompareCommits::keyComparesWithTheWorkingDirectory()
{
    TestRepository repository;
    repository.write(u"story"_s, "first\n");
    repository.write(u"removed"_s, "was here\n");
    repository.commit(u"First"_s);
    repository.write(u"story"_s, "second\n");
    repository.commit(u"Second"_s);
    repository.write(u"story"_s, "staged\n");
    repository.write(u"staged"_s, "added\n");
    repository.git({u"add"_s, u"--all"_s});
    repository.write(u"story"_s, "disk\n");
    QFile::remove(repository.path(u"removed"_s));
    repository.write(u"folder/untracked"_s, "new\n");
    const QString first = nameOf(repository, u"HEAD~1"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);

    app.clickCommit(u"First"_s);
    app.press(Qt::CTRL | Qt::Key_D);

    // This also brings the Diff tab to the front.
    QTRY_COMPARE(sides(app), QStringList({first, u"Working directory"_s}));
    QTRY_COMPARE(files(app),
                 QStringList({u"Diff with: "_s + first,
                              u"  Second.txt, added"_s,
                              u"  removed, deleted"_s,
                              u"  staged, added"_s,
                              u"  story, modified"_s,
                              u"  folder/untracked, untracked"_s}));
    chooseFile(app, u"story"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-first"_s, u"+disk"_s}));
    chooseFile(app, u"untracked"_s);
    QTRY_COMPARE(changedLines(app), QStringList{u"+new"_s});

    clickButton(app, u"swapSides"_s);
    QTRY_COMPARE(sides(app), QStringList({u"Working directory"_s, first}));
    QTRY_COMPARE(files(app),
                 QStringList({u"Diff with: Working directory"_s,
                              u"  Second.txt, deleted"_s,
                              u"  removed, added"_s,
                              u"  staged, deleted"_s,
                              u"  story, modified"_s,
                              u"  folder/untracked, untracked"_s}));
    QTRY_COMPARE(changedLines(app), QStringList{u"-new"_s});
    chooseFile(app, u"story"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-disk"_s, u"+first"_s}));
    QVERIFY(app.find<QPlainTextEdit>(u"diffText"_s)->toPlainText().contains(u"--- a/story\n+++ b/story"_s));
    chooseFile(app, u"removed"_s);
    QTRY_COMPARE(changedLines(app), QStringList{u"+was here"_s});
}

void TestCompareCommits::bareRepositoryHasNoWorkingDirectoryToCompare()
{
    const TestRepository source = story();
    const QString path = newTemporaryDirectory() + u"/bare.git"_s;
    source.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, path});
    AppDriver app({path});
    QTRY_COMPARE(app.subjects().size(), 4);

    app.openCommitMenu(u"Two"_s);

    QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(u"Compare to Working Directory"_s));
    QVERIFY(app.enabledEntries(u"commitMenu"_s).contains(u"Select as Comparison Base"_s));
}

void TestCompareCommits::uncommittedRowsCanBeCompared()
{
    const TestRepository repository = story();
    repository.write(u"story"_s, "staged\n");
    repository.git({u"add"_s, u"story"_s});
    repository.write(u"story"_s, "disk\n");
    repository.write(u"untracked"_s, "new\n");
    AppDriver app({repository.path()});
    openDiffTab(app);

    app.clickCommit(u"One"_s);
    app.clickCommit(u"Commit index"_s, Qt::ControlModifier);
    QTRY_COMPARE(sides(app), QStringList({nameOf(repository, u"HEAD~3"_s), u"Commit index"_s}));
    QTRY_COMPARE(files(app).mid(1), QStringList{u"  story, modified"_s});
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+staged"_s}));

    app.clickCommit(u"Commit index"_s);
    app.clickCommit(u"One"_s, Qt::ControlModifier);
    QTRY_COMPARE(changedLines(app), QStringList({u"-staged"_s, u"+One"_s}));

    app.clickCommit(u"Commit index"_s);
    app.clickCommit(u"Working directory"_s, Qt::ControlModifier);
    QTRY_COMPARE(files(app), QStringList({u"Diff with: Commit index"_s, u"  story, modified"_s, u"  untracked, untracked"_s}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-staged"_s, u"+disk"_s}));

    app.clickCommit(u"Working directory"_s);
    app.clickCommit(u"Commit index"_s, Qt::ControlModifier);
    QTRY_COMPARE(files(app), QStringList({u"Diff with: Working directory"_s, u"  story, modified"_s, u"  untracked, untracked"_s}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-disk"_s, u"+staged"_s}));
}

void TestCompareCommits::conflictsCanBeSwapped()
{
    TestRepository repository;
    repository.write(u"both"_s, "base\n");
    repository.write(u"gone"_s, "base\n");
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s});
    repository.write(u"both"_s, "theirs\n");
    repository.write(u"gone"_s, "theirs\n");
    repository.commit(u"Theirs"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"both"_s, "ours\n");
    QFile::remove(repository.path(u"gone"_s));
    repository.commit(u"Ours"_s);
    // Git reports the conflict as a failure.
    repository.git({u"-c"_s, u"alias.try=!git merge --quiet other >/dev/null || true"_s, u"try"_s});
    AppDriver app({repository.path()});
    openDiffTab(app);

    app.clickCommit(u"Working directory"_s);
    app.clickCommit(u"Commit index"_s, Qt::ControlModifier);

    QTRY_COMPARE(files(app), QStringList({u"Diff with: Working directory"_s, u"  both, conflicted"_s, u"  gone, conflicted"_s}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-<<<<<<< HEAD"_s, u"-======="_s, u"-theirs"_s, u"->>>>>>> other"_s}));
    chooseFile(app, u"gone"_s);
    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"This file is in conflict. The current branch doesn’t have it."_s);

    // Compared with a commit, the file on disk is what counts.
    app.clickCommit(u"Base"_s);
    app.press(Qt::CTRL | Qt::Key_D);
    QTRY_COMPARE(files(app).mid(1), QStringList({u"  Ours.txt, added"_s, u"  Theirs.txt, added"_s, u"  both, modified"_s, u"  gone, modified"_s}));
    chooseFile(app, u"gone"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-base"_s, u"+theirs"_s}));
}

void TestCompareCommits::submodulesAreDescribedInBothDirections()
{
    const TestRepository library = Fixtures::linear();
    TestRepository repository;
    repository.git({u"-c"_s, u"protocol.file.allow=always"_s, u"submodule"_s, u"--quiet"_s, u"add"_s, library.path(), u"library"_s});
    repository.commit(u"First"_s);
    const QString before = library.id();
    const QString after = library.id(u"HEAD~1"_s);
    repository.git({u"-C"_s, u"library"_s, u"checkout"_s, u"--quiet"_s, after});
    AppDriver app({repository.path()});
    openDiffTab(app);

    app.press(Qt::CTRL | Qt::Key_D);
    QTRY_COMPARE(files(app).mid(1), QStringList{u"  library, modified"_s});
    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"The submodule changed from commit %1 to %2."_s.arg(before, after));

    clickButton(app, u"swapSides"_s);
    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"The submodule changed from commit %1 to %2."_s.arg(after, before));
}

void TestCompareCommits::picturesFollowTheDirection()
{
    const auto picture = [](int size) {
        QImage image(size, size, QImage::Format_RGB32);
        image.fill(Qt::red);
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        return bytes;
    };
    TestRepository repository;
    repository.write(u"changed.png"_s, picture(16));
    repository.commit(u"First"_s);
    repository.write(u"changed.png"_s, picture(32));
    repository.write(u"untracked.png"_s, picture(48));
    AppDriver app({repository.path()});
    openDiffTab(app);

    app.press(Qt::CTRL | Qt::Key_D);
    QTRY_COMPARE(files(app).size(), 3);
    QTRY_COMPARE(pictures(app), QStringList({u"Before: 16 × 16 pixels"_s, u"After: 32 × 32 pixels"_s}));

    clickButton(app, u"swapSides"_s);
    QTRY_COMPARE(pictures(app), QStringList({u"Before: 32 × 32 pixels"_s, u"After: 16 × 16 pixels"_s}));
    chooseFile(app, u"untracked"_s);
    QTRY_COMPARE(pictures(app), QStringList({u"Deleted: 48 × 48 pixels"_s, QString()}));
}

void TestCompareCommits::markedBaseIsComparedWithTheSelection()
{
    const TestRepository repository = story();
    const QString two = nameOf(repository, u"HEAD~2"_s);
    AppDriver app({repository.path()});
    openDiffTab(app);
    QCOMPARE(markedBases(app), QStringList());

    app.clickCommit(u"Two"_s);
    app.press(Qt::CTRL | Qt::Key_L);
    QCOMPARE(markedBases(app), QStringList{u"Two"_s});

    app.clickCommit(u"Four"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Three"_s, u"+Four"_s}));
    app.press(Qt::CTRL | Qt::Key_R);
    QTRY_COMPARE(sides(app), QStringList({two, nameOf(repository, u"HEAD"_s)}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-Two"_s, u"+Four"_s}));

    // The mark stays for the next comparison, and the focus is still in the grid.
    app.clickCommit(u"One"_s);
    app.press(Qt::CTRL | Qt::Key_R);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Two"_s, u"+One"_s}));
    QCOMPARE(markedBases(app), QStringList{u"Two"_s});

    app.clickCommit(u"Working directory"_s);
    app.press(Qt::CTRL | Qt::Key_R);
    QTRY_COMPARE(sides(app), QStringList({two, u"Working directory"_s}));

    // Marking another replaces it, and marking it again removes it.
    app.clickCommit(u"Three"_s);
    app.press(Qt::CTRL | Qt::Key_L);
    QCOMPARE(markedBases(app), QStringList{u"Three"_s});
    app.press(Qt::CTRL | Qt::Key_L);
    QCOMPARE(markedBases(app), QStringList());
    app.clickCommit(u"One"_s);
    app.press(Qt::CTRL | Qt::Key_R);
    QVERIFY(!app.shows(u"comparisonBase"_s));
}

void TestCompareCommits::hiddenBaseCanStillBeCompared()
{
    const TestRepository repository = story();
    const QString one = nameOf(repository, u"HEAD~3"_s);
    AppDriver app({repository.path()});
    openDiffTab(app);
    app.clickCommit(u"One"_s);
    app.press(Qt::CTRL | Qt::Key_L);

    app.press(Qt::CTRL | Qt::Key_E);
    app.press(Qt::Key_F);
    app.press(Qt::Key_O);
    app.press(Qt::Key_U);
    app.press(Qt::Key_Return);
    QTRY_COMPARE(app.subjects(), QStringList{u"Four"_s});
    app.clickCommit(u"Four"_s);
    app.press(Qt::CTRL | Qt::Key_R);

    QTRY_COMPARE(sides(app), QStringList({one, nameOf(repository, u"HEAD"_s)}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Four"_s}));

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    QTRY_COMPARE(app.subjects().size(), 4);
    QTRY_COMPARE(markedBases(app), QStringList{u"One"_s});
}

void TestCompareCommits::moreThanTwoAsksForFewer()
{
    const TestRepository repository = story();
    AppDriver app({repository.path()});
    openDiffTab(app);

    app.clickCommit(u"Four"_s);
    app.clickCommit(u"One"_s, Qt::ControlModifier);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Four"_s, u"+One"_s}));
    app.clickCommit(u"Two"_s, Qt::ControlModifier);
    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"Select one commit to see its changes, or two to compare them."_s);
    QCOMPARE(files(app), QStringList());
    QVERIFY(!app.shows(u"comparisonBase"_s));

    app.press(Qt::CTRL | Qt::Key_2);
    QTRY_VERIFY(shownCommit(app).contains(repository.id(u"HEAD~2"_s)));
    // Without the latest, the one selected before it is the latest.
    app.clickCommit(u"Two"_s, Qt::ControlModifier);
    QTRY_VERIFY(shownCommit(app).contains(repository.id(u"HEAD~3"_s)));

    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Four"_s, u"+One"_s}));
}

void TestCompareCommits::rangeStartsAtTheBase()
{
    const TestRepository repository = story();
    AppDriver app({repository.path()});
    openDiffTab(app);

    app.clickCommit(u"Three"_s);
    app.press(Qt::SHIFT | Qt::Key_Down);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Three"_s, u"+Two"_s}));

    app.clickCommit(u"Two"_s);
    app.press(Qt::SHIFT | Qt::Key_Up);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Two"_s, u"+Three"_s}));

    app.clickCommit(u"One"_s);
    app.clickCommit(u"Four"_s, Qt::ShiftModifier);
    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"Select one commit to see its changes, or two to compare them."_s);
    app.clickCommit(u"Two"_s, Qt::ControlModifier);
    app.clickCommit(u"Three"_s, Qt::ControlModifier);
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Four"_s}));
}

void TestCompareCommits::menuOffersWhatApplies()
{
    const QStringList all{u"Compare to Working Directory"_s,
                          u"Select as Comparison Base"_s,
                          u"Compare to Base"_s,
                          u"Swap Base and Target"_s,
                          u"Stop Comparing"_s};
    const TestRepository repository = story();
    AppDriver app({repository.path()});
    openDiffTab(app);
    const auto offered = [&](const QString &row) {
        app.openCommitMenu(row);
        QStringList enabled = app.enabledEntries(u"commitMenu"_s);
        const QStringList disabled = app.disabledEntries(u"commitMenu"_s);
        for (const QString &entry : all) {
            if (enabled.contains(entry) == disabled.contains(entry)) {
                qFatal("The menu must have the entry %s once", qPrintable(entry));
            }
        }
        enabled.removeIf([&](const QString &entry) {
            return !all.contains(entry);
        });
        closeMenus();
        return enabled;
    };

    QCOMPARE(offered(u"Two"_s), QStringList({all[0], all[1]}));
    QCOMPARE(offered(u"Working directory"_s), QStringList());
    QCOMPARE(offered(u"Commit index"_s), QStringList());

    app.openCommitMenu(u"Two"_s);
    app.choose(u"commitMenu"_s, all[1]);
    QCOMPARE(markedBases(app), QStringList{u"Two"_s});
    QCOMPARE(offered(u"Two"_s), QStringList({all[0], all[1]}));
    QCOMPARE(offered(u"Four"_s), QStringList({all[0], all[1], all[2]}));
    QCOMPARE(offered(u"Commit index"_s), QStringList{all[2]});

    app.clickCommit(u"Four"_s);
    app.clickCommit(u"One"_s, Qt::ControlModifier);
    // Asking for the menu of the first one doesn't turn the comparison round.
    QCOMPARE(offered(u"Four"_s), all);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Four"_s, u"+One"_s}));
    app.openCommitMenu(u"One"_s);
    app.choose(u"commitMenu"_s, all[3]);
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Four"_s}));
}

void TestCompareCommits::keysActOnlyInTheirOwnPanel()
{
    const TestRepository repository = story();
    AppDriver app({repository.path()});
    openDiffTab(app);
    app.clickCommit(u"Two"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-One"_s, u"+Two"_s}));
    const auto marksWords = [&app] {
        auto *text = app.find<QPlainTextEdit>(u"diffText"_s);
        QContextMenuEvent event(QContextMenuEvent::Keyboard, QPoint(5, 5), text->mapToGlobal(QPoint(5, 5)));
        QApplication::sendEvent(text, &event);
        const auto *menu = app.find<QMenu>(u"viewerMenu"_s);
        const QList<QAction *> actions = menu ? menu->actions() : QList<QAction *>();
        const auto words = std::ranges::find_if(actions, [](const QAction *action) {
            return action->text().remove(u'&') == u"Mark Changed Words"_s;
        });
        const bool isChecked = words != actions.end() && (*words)->isChecked();
        closeMenus();
        return isChecked;
    };
    QVERIFY(marksWords());

    // In the viewer, Ctrl+D marks words, and the grid's other keys do nothing.
    app.find(u"diffText"_s)->setFocus();
    app.press(Qt::CTRL | Qt::Key_D);
    QVERIFY(!marksWords());
    app.press(Qt::CTRL | Qt::Key_L);
    QCOMPARE(markedBases(app), QStringList());
    QVERIFY(!app.shows(u"comparisonBase"_s));

    // In the file list, neither happens.
    app.find(u"fileList"_s)->setFocus();
    app.press(Qt::CTRL | Qt::Key_D);
    QVERIFY(!app.shows(u"comparisonBase"_s));

    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_D);
    QTRY_COMPARE(sides(app), QStringList({nameOf(repository, u"HEAD~2"_s), u"Working directory"_s}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-Two"_s, u"+Four"_s}));
    QVERIFY(!marksWords());
}

void TestCompareCommits::refreshKeepsTheComparison()
{
    TestRepository repository = story();
    const QString two = nameOf(repository, u"HEAD~2"_s);
    AppDriver app({repository.path()});
    openDiffTab(app);
    app.clickCommit(u"One"_s);
    app.press(Qt::CTRL | Qt::Key_L);
    app.clickCommit(u"Two"_s);
    app.press(Qt::CTRL | Qt::Key_D);
    clickButton(app, u"swapSides"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Four"_s, u"+Two"_s}));

    repository.write(u"story"_s, "disk\n");
    repository.commit(u"Five"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(changedLines(app), QStringList({u"-disk"_s, u"+Two"_s}));
    QTRY_COMPARE(app.subjects().first(), u"Five"_s);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Two"_s});
    QCOMPARE(sides(app), QStringList({u"Working directory"_s, two}));
    QCOMPARE(markedBases(app), QStringList{u"One"_s});
}

void TestCompareCommits::refreshKeepsTheOrderOfTheSelection()
{
    TestRepository repository = story();
    const QStringList expected{nameOf(repository, u"HEAD"_s), nameOf(repository, u"HEAD~3"_s)};
    AppDriver app({repository.path()});
    openDiffTab(app);
    app.clickCommit(u"Four"_s);
    app.clickCommit(u"One"_s, Qt::ControlModifier);
    // Commands now apply to the first one, but it is still the base.
    app.openCommitMenu(u"Four"_s);
    closeMenus();
    QTRY_COMPARE(sides(app), expected);

    repository.commit(u"Five"_s);
    app.press(Qt::Key_F5);

    QTRY_COMPARE(app.subjects().first(), u"Five"_s);
    QCOMPARE(app.selectedSubjects(), QStringList({u"Four"_s, u"One"_s}));
    QCOMPARE(sides(app), expected);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Four"_s, u"+One"_s}));
    // Offscreen the closed menu still counts as the active window, so keys would go there.
    QTabBar *tabs = app.find<QTabWidget>(u"detailTabs"_s)->tabBar();
    QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(0).center());
    QTRY_VERIFY(shownCommit(app).contains(repository.id(u"HEAD~1"_s)));
}

void TestCompareCommits::anotherRepositoryForgetsTheBase()
{
    const TestRepository repository = story();
    const TestRepository other = Fixtures::linear();
    AppDriver app({repository.path()});
    openDiffTab(app);
    app.press(Qt::CTRL | Qt::Key_L);
    app.press(Qt::CTRL | Qt::Key_D);
    QTRY_VERIFY(app.shows(u"comparisonBase"_s));

    app.openWithPicker(other.path());

    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Commit 3"_s});
    QVERIFY(!app.shows(u"comparisonBase"_s));
    app.openCommitMenu(u"Commit 1"_s);
    QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(u"Compare to Base"_s));
}

APP_TEST_MAIN(TestCompareCommits)
#include "test_comparecommits.moc"
