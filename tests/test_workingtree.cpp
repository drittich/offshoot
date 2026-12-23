#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

using namespace Qt::StringLiterals;

namespace
{
const QStringList cleanRows{u"Working directory: no changes"_s, u"Commit index: no changes"_s};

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

QString notice(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"diffNotice"_s);
    return label ? label->text() : QString();
}

QString heading(const TestRepository &repository, const QString &revision, const QString &subject)
{
    return u"Diff with: %1 %2"_s.arg(repository.git({u"rev-parse"_s, u"--short"_s, revision}), subject);
}

/// "Theirs" merged into "Ours" on main: "both" was changed on both sides, "gone" deleted here and changed there.
TestRepository conflicted()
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
    return repository;
}
}

class TestWorkingTree : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void rowsCountChangesByKind();
    void countsFollowARefresh();
    void bareRepositoryHasNoRows();
    void workingDirectoryShowsUnstagedChanges();
    void commitIndexShowsStagedChanges();
    void conflictsAreShown();
    void untrackedFilesAreShown_data();
    void untrackedFilesAreShown();
    void largeChangesAreCounted();
    void changedSubmoduleIsDescribed();
    void touchedFileIsNotAChange();
    void refreshReadsTheShownDiffAgain();
    void rowsWorkWithoutCommits();
    void rowsWorkWithDetachedHead();
    void commandsNeedingACommitAreDisabled();
    void keyTogglesBetweenRowsAndHead();
    void rowsStaySelectedWhenTheFilterChanges();
    void userSettingsDoNotChangeWhatIsShown();
};

void TestWorkingTree::rowsCountChangesByKind()
{
    TestRepository repository;
    for (const QString &name : {u"edited"_s, u"edited too"_s, u"deleted"_s, u"old name"_s, u"staged"_s}) {
        repository.write(name, name.toUtf8() + " has contents of its own\n");
    }
    repository.commit(u"First"_s);
    repository.write(u"edited"_s, "new\n");
    repository.write(u"edited too"_s, "new\n");
    QFile::remove(repository.path(u"deleted"_s));
    repository.write(u"folder/one"_s, "1\n");
    repository.write(u"folder/two"_s, "2\n");
    repository.write(u"folder/three"_s, "3\n");
    repository.write(u"staged"_s, "new\n");
    repository.write(u"added"_s, "new\n");
    repository.git({u"add"_s, u"staged"_s, u"added"_s});
    repository.git({u"mv"_s, u"old name"_s, u"new name"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(app.workingRows(),
                 QStringList({u"Working directory: 2 modified, 1 deleted, 3 untracked"_s, u"Commit index: 1 modified, 1 added, 1 renamed"_s}));
    QCOMPARE(app.subjects(), QStringList{u"First"_s});
    QCOMPARE(app.selectedSubjects(), QStringList{u"First"_s});
}

void TestWorkingTree::countsFollowARefresh()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), cleanRows);

    repository.write(u"Commit 1.txt"_s, "edited\n");
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: 1 modified"_s, u"Commit index: no changes"_s}));

    repository.git({u"add"_s, u"--all"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: no changes"_s, u"Commit index: 1 modified"_s}));
}

void TestWorkingTree::bareRepositoryHasNoRows()
{
    const TestRepository source = Fixtures::linear();
    const QString path = newTemporaryDirectory() + u"/bare.git"_s;
    source.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, path});

    AppDriver app({path});

    QTRY_COMPARE(app.subjects().size(), 3);
    QCOMPARE(app.workingRows(), QStringList());
    QVERIFY(!app.menuItem(u"Navigate"_s, u"Working Directory or HEAD"_s)->isEnabled());
}

void TestWorkingTree::workingDirectoryShowsUnstagedChanges()
{
    TestRepository repository;
    repository.write(u"both"_s, "one\n");
    repository.write(u"deleted"_s, "was here\n");
    repository.commit(u"First"_s);
    repository.write(u"both"_s, "two\n");
    repository.git({u"add"_s, u"both"_s});
    repository.write(u"both"_s, "three\n");
    QFile::remove(repository.path(u"deleted"_s));
    repository.write(u"new"_s, "new\n");
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1);
    app.press(Qt::CTRL | Qt::Key_3);

    app.clickCommit(u"Working directory"_s);

    QTRY_COMPARE(files(app), QStringList({u"Diff with: Commit index"_s, u"  both, modified"_s, u"  deleted, deleted"_s, u"  new, untracked"_s}));
    chooseFile(app, u"both"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-two"_s, u"+three"_s}));
    chooseFile(app, u"deleted"_s);
    QTRY_COMPARE(changedLines(app), QStringList{u"-was here"_s});
    chooseFile(app, u"new"_s);
    QTRY_COMPARE(changedLines(app), QStringList{u"+new"_s});
}

void TestWorkingTree::commitIndexShowsStagedChanges()
{
    TestRepository repository;
    repository.write(u"both"_s, "one\n");
    repository.write(u"old name"_s, "a file\nto be renamed\n");
    repository.commit(u"First"_s);
    repository.write(u"both"_s, "two\n");
    repository.git({u"add"_s, u"both"_s});
    repository.git({u"mv"_s, u"old name"_s, u"new name"_s});
    repository.write(u"both"_s, "three\n");
    repository.write(u"untracked"_s, "new\n");
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1);
    app.press(Qt::CTRL | Qt::Key_3);

    app.clickCommit(u"Commit index"_s);

    QTRY_COMPARE(files(app), QStringList({heading(repository, u"HEAD"_s, u"First"_s), u"  both, modified"_s, u"  old name → new name, renamed"_s}));
    QTRY_COMPARE(changedLines(app), QStringList({u"-one"_s, u"+two"_s}));
    chooseFile(app, u"new name"_s);
    QTRY_COMPARE(notice(app), u"The file was renamed from old name. Its contents are the same."_s);
}

void TestWorkingTree::conflictsAreShown()
{
    const TestRepository repository = conflicted();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: 2 conflicted"_s, u"Commit index: 1 added"_s}));
    app.press(Qt::CTRL | Qt::Key_3);

    app.clickCommit(u"Working directory"_s);

    QTRY_COMPARE(files(app), QStringList({u"Diff with: Commit index"_s, u"  both, conflicted"_s, u"  gone, conflicted"_s}));
    // Compared with the current branch's version.
    QTRY_COMPARE(changedLines(app), QStringList({u"+<<<<<<< HEAD"_s, u"+======="_s, u"+theirs"_s, u"+>>>>>>> other"_s}));
    chooseFile(app, u"gone"_s);
    QTRY_COMPARE(notice(app), u"This file is in conflict. The current branch doesn’t have it."_s);

    app.clickCommit(u"Commit index"_s);
    QTRY_COMPARE(files(app), QStringList({heading(repository, u"HEAD"_s, u"Ours"_s), u"  Theirs.txt, added"_s}));
}

void TestWorkingTree::untrackedFilesAreShown_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QStringList>("lines");
    QTest::addColumn<QString>("description");
    QTest::newRow("text") << u"sub/plain"_s << QStringList{u"+text"_s} << QString();
    QTest::newRow("dash") << u"-"_s << QStringList{u"+dash"_s} << QString();
    QTest::newRow("option") << u"--stat"_s << QStringList{u"+option"_s} << QString();
    QTest::newRow("empty") << u"empty"_s << QStringList() << u"This untracked file is empty."_s;
    QTest::newRow("binary") << u"binary"_s << QStringList() << u"This binary file is untracked."_s;
    QTest::newRow("link to a file") << u"file-link"_s << QStringList{u"+sub/plain"_s} << QString();
    QTest::newRow("link to a folder") << u"folder-link"_s << QStringList() << u"This untracked item is a link to a folder."_s;
    QTest::newRow("repository") << u"nested/"_s << QStringList() << u"This untracked folder is a Git repository of its own."_s;
}

void TestWorkingTree::untrackedFilesAreShown()
{
    QFETCH(const QString, name);
    QFETCH(const QStringList, lines);
    QFETCH(const QString, description);
    TestRepository repository = Fixtures::linear(1);
    repository.write(u"sub/plain"_s, "text\n");
    repository.write(u"-"_s, "dash\n");
    repository.write(u"--stat"_s, "option\n");
    repository.write(u"empty"_s, {});
    repository.write(u"binary"_s, QByteArray("\0\1\2", 3));
    QFile::link(u"sub/plain"_s, repository.path(u"file-link"_s));
    QFile::link(u"sub"_s, repository.path(u"folder-link"_s));
    repository.git({u"init"_s, u"--quiet"_s, u"nested"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1);
    app.press(Qt::CTRL | Qt::Key_3);
    app.clickCommit(u"Working directory"_s);
    QTRY_COMPARE(files(app).size(), 9);

    chooseFile(app, name + u", untracked"_s);

    QTRY_COMPARE(changedLines(app), lines);
    QTRY_COMPARE(notice(app), description);
    QCOMPARE(app.message(), QString());
}

void TestWorkingTree::largeChangesAreCounted()
{
    const TestRepository repository = conflicted();
    const QByteArray large = QByteArray("a line of generated text\n").repeated(60000);
    repository.write(u"both"_s, large);
    repository.write(u"untracked"_s, large);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    app.press(Qt::CTRL | Qt::Key_3);
    app.clickCommit(u"Working directory"_s);

    QTRY_COMPARE(notice(app).remove(u','), u"This diff is large so it is not shown automatically. Lines added: 60000. Lines removed: 1."_s);
    chooseFile(app, u"untracked, untracked"_s);
    QTRY_COMPARE(notice(app).remove(u','), u"This diff is large so it is not shown automatically. Lines added: 60000. Lines removed: 0."_s);
}

void TestWorkingTree::changedSubmoduleIsDescribed()
{
    TestRepository library = Fixtures::linear(2);
    TestRepository repository = Fixtures::linear(1);
    repository.git({u"-c"_s, u"protocol.file.allow=always"_s, u"submodule"_s, u"--quiet"_s, u"add"_s, library.path(), u"library"_s});
    repository.commit(u"Add library"_s);
    const TestRepository checkedOut = TestRepository::at(repository.path(u"library"_s));
    checkedOut.write(u"Commit 1.txt"_s, "edited\n");
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows().value(0), u"Working directory: 1 modified"_s);
    app.press(Qt::CTRL | Qt::Key_3);

    app.clickCommit(u"Working directory"_s);
    QTRY_COMPARE(notice(app), u"The submodule is still at commit %1, but has uncommitted changes."_s.arg(library.id()));

    checkedOut.git({u"checkout"_s, u"--quiet"_s, u"--force"_s, u"HEAD~1"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(notice(app), u"The submodule changed from commit %1 to %2."_s.arg(library.id(), library.id(u"HEAD~1"_s)));
}

void TestWorkingTree::touchedFileIsNotAChange()
{
    const TestRepository repository = Fixtures::linear(1);
    repository.write(u"Commit 1.txt"_s, "Commit 1\n");
    QFile file(repository.path(u"Commit 1.txt"_s));
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.setFileTime(QDateTime::currentDateTime().addDays(-1), QFileDevice::FileModificationTime));
    file.close();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), cleanRows);
    app.press(Qt::CTRL | Qt::Key_3);

    app.clickCommit(u"Working directory"_s);

    QTRY_COMPARE(files(app), QStringList({u"Diff with: Commit index"_s, u"  No changes"_s}));
}

void TestWorkingTree::refreshReadsTheShownDiffAgain()
{
    const TestRepository repository = Fixtures::linear(1);
    repository.write(u"Commit 1.txt"_s, "first edit\n");
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1);
    app.press(Qt::CTRL | Qt::Key_3);
    app.clickCommit(u"Working directory"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Commit 1"_s, u"+first edit"_s}));

    repository.write(u"Commit 1.txt"_s, "second edit\n");
    app.press(Qt::Key_F5);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Commit 1"_s, u"+second edit"_s}));
    QCOMPARE(app.selectedWorkingRows(), QStringList{u"Working directory: 1 modified"_s});
    QCOMPARE(app.selectedSubjects(), QStringList());

    repository.git({u"add"_s, u"--all"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(files(app), QStringList({u"Diff with: Commit index"_s, u"  No changes"_s}));

    app.clickCommit(u"Commit index"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"-Commit 1"_s, u"+second edit"_s}));
}

void TestWorkingTree::rowsWorkWithoutCommits()
{
    TestRepository repository = Fixtures::empty();
    repository.write(u"staged"_s, "ready\n");
    repository.git({u"add"_s, u"staged"_s});
    repository.write(u"untracked"_s, "not yet\n");
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: 1 untracked"_s, u"Commit index: 1 added"_s}));
    QVERIFY(app.shows(u"emptyRepositoryMessage"_s));
    app.press(Qt::CTRL | Qt::Key_3);

    // With nothing else to select, it starts there.
    QTRY_COMPARE(files(app), QStringList({u"Diff with: Commit index"_s, u"  untracked, untracked"_s}));
    app.clickCommit(u"Commit index"_s);
    QTRY_COMPARE(files(app), QStringList({u"Diff with: empty tree"_s, u"  staged, added"_s}));
    QTRY_COMPARE(changedLines(app), QStringList{u"+ready"_s});

    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_Backslash);
    QCOMPARE(app.selectedWorkingRows(), QStringList{u"Working directory: 1 untracked"_s});

    repository.git({u"commit"_s, u"--quiet"_s, u"--message"_s, u"First"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.subjects(), QStringList{u"First"_s});
    QVERIFY(!app.shows(u"emptyRepositoryMessage"_s));
}

void TestWorkingTree::rowsWorkWithDetachedHead()
{
    const TestRepository repository = Fixtures::detachedHead();
    repository.write(u"Commit 1.txt"_s, "edited\n");
    repository.git({u"add"_s, u"--all"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: no changes"_s, u"Commit index: 1 modified"_s}));
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Commit 2"_s});
    app.press(Qt::CTRL | Qt::Key_3);

    app.clickCommit(u"Commit index"_s);

    QTRY_COMPARE(files(app), QStringList({heading(repository, u"HEAD"_s, u"Commit 2"_s), u"  Commit 1.txt, modified"_s}));
    // The line leads to HEAD, not to the branch above it.
    QTRY_COMPARE(app.commitIndex(u"Commit index"_s).data(Qt::AccessibleDescriptionRole).toString(),
                 u"Lane 1. Parent %1 in lane 1."_s.arg(repository.git({u"rev-parse"_s, u"--short"_s, u"HEAD"_s})));
    QCOMPARE(app.commitIndex(u"Working directory"_s).data(Qt::AccessibleDescriptionRole).toString(), u"Lane 1. Parent Commit index in lane 1."_s);
    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_Backslash);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Commit 2"_s});
}

void TestWorkingTree::commandsNeedingACommitAreDisabled()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    QVERIFY(app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());

    for (const QString &row : {u"Working directory"_s, u"Commit index"_s}) {
        app.clickCommit(row);
        QVERIFY(!app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());
        QVERIFY(!app.menuItem(u"Commands"_s, u"Create Tag…"_s)->isEnabled());

        app.openCommitMenu(row);
        const QStringList disabled = app.disabledEntries(u"commitMenu"_s);
        for (const QString &entry : {u"Create Branch…"_s, u"Create Tag…"_s, u"Rename Branch"_s, u"Delete Branch or Tag"_s}) {
            QVERIFY2(disabled.contains(entry), qPrintable(entry));
        }
        app.choose(u"commitMenu"_s, u"Copy to Clipboard"_s);
        QTRY_VERIFY(!app.disabledEntries(u"copyCommitMenu"_s).isEmpty());
        QCOMPARE(app.enabledEntries(u"copyCommitMenu"_s), QStringList());
        while (QWidget *popup = QApplication::activePopupWidget()) {
            popup->close();
        }
    }

    app.clickCommit(u"Commit 3"_s);
    QVERIFY(app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());
}

void TestWorkingTree::keyTogglesBetweenRowsAndHead()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), cleanRows);
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Commit 3"_s});

    app.press(Qt::CTRL | Qt::Key_Backslash);
    QCOMPARE(app.selectedWorkingRows(), QStringList{cleanRows[0]});
    QCOMPARE(app.selectedSubjects(), QStringList());
    app.press(Qt::CTRL | Qt::Key_Backslash);
    QCOMPARE(app.selectedWorkingRows(), QStringList());
    QCOMPARE(app.selectedSubjects(), QStringList{u"Commit 3"_s});

    app.clickCommit(u"Commit index"_s);
    app.press(Qt::CTRL | Qt::Key_Backslash);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Commit 3"_s});

    app.clickCommit(u"Commit 1"_s);
    app.press(Qt::CTRL | Qt::Key_Backslash);
    QCOMPARE(app.selectedWorkingRows(), QStringList{cleanRows[0]});
}

void TestWorkingTree::rowsStaySelectedWhenTheFilterChanges()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), cleanRows);
    QTRY_COMPARE(app.subjects().size(), 3);
    app.clickCommit(u"Commit index"_s);

    app.press(Qt::CTRL | Qt::Key_E);
    QTest::keyClicks(QApplication::focusWidget(), u"Commit 1"_s);
    app.press(Qt::Key_Return);
    QTRY_COMPARE(app.subjects(), QStringList{u"Commit 1"_s});
    QCOMPARE(app.selectedWorkingRows(), QStringList{cleanRows[1]});

    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    QTRY_COMPARE(app.subjects().size(), 3);
    QCOMPARE(app.selectedWorkingRows(), QStringList{cleanRows[1]});
}

void TestWorkingTree::userSettingsDoNotChangeWhatIsShown()
{
    TestRepository repository = Fixtures::linear(1);
    for (const QString &setting : {u"status.showUntrackedFiles=no"_s,
                                   u"status.renames=false"_s,
                                   u"diff.mnemonicPrefix=true"_s,
                                   u"diff.noprefix=true"_s,
                                   u"diff.external=false"_s,
                                   u"diff.context=0"_s,
                                   u"color.ui=always"_s}) {
        repository.git({u"config"_s, setting.section(u'=', 0, 0), setting.section(u'=', 1)});
    }
    repository.git({u"mv"_s, u"Commit 1.txt"_s, u"moved"_s});
    repository.write(u"moved"_s, "Commit 1\nmore\n");
    repository.write(u"new"_s, "new\n");
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: 1 modified, 1 untracked"_s, u"Commit index: 1 renamed"_s}));
    app.press(Qt::CTRL | Qt::Key_3);

    app.clickCommit(u"Working directory"_s);

    QTRY_COMPARE(changedLines(app), QStringList{u"+more"_s});
    const QString text = app.find<QPlainTextEdit>(u"diffText"_s)->toPlainText();
    QVERIFY2(text.startsWith(u"diff --git a/moved b/moved\n"_s), qPrintable(text));
    QVERIFY2(text.contains(u"\n Commit 1\n"_s), qPrintable(text));
}

APP_TEST_MAIN(TestWorkingTree)
#include "test_workingtree.moc"
