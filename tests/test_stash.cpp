#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>
#include <QCheckBox>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

using namespace Qt::StringLiterals;

class TestStash : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void selectingShowsChanges();
    void selectingAnythingElseEndsShowing();
    void comparingEndsShowing();
    void showingSurvivesRefresh();
    void stashOnLostCommitIsShown();
    void stashes_data();
    void stashes();
    void cancelStashesNothing();
    void explainsNothingToStash();
    void unfinishedMergeIsNotStashedAway();
    void popsLatest();
    void latestThatChangedIsNotPopped();
    void appliesChosen();
    void popsChosen();
    void restoresStagedState();
    void keepsStagedWork();
    void dropsAfterConfirmation();
    void cancelIsDefaultForDropping_data();
    void cancelIsDefaultForDropping();
    void conflictKeepsStash_data();
    void conflictKeepsStash();
    void unresolvedConflictsComeFirst();
    void overlappingChangesStopPop();
    void untrackedFileIsNotOverwritten();
    void shiftedStashIsFound_data();
    void shiftedStashIsFound();
    void vanishedStashIsNotReplacedByAnother_data();
    void vanishedStashIsNotReplacedByAnother();
    void stashDroppedByMistakeIsPutBack();
    void bareRepositoryOnlyShows();
};

namespace
{
const QKeySequence stashKeys = Qt::CTRL | Qt::ALT | Qt::Key_Up;
const QKeySequence popKeys = Qt::CTRL | Qt::ALT | Qt::Key_Down;

/// Commits "First" with a.txt and b.txt, and "Second".
TestRepository withFiles()
{
    TestRepository repository;
    repository.write(u"a.txt"_s, "a\n");
    repository.write(u"b.txt"_s, "b\n");
    repository.commit(u"First"_s);
    repository.commit(u"Second"_s);
    return repository;
}

/// Changes a file and stashes that, together with any untracked files.
void stashChange(const TestRepository &repository, const QString &file, const QByteArray &content, const QString &message)
{
    repository.write(file, content);
    QStringList arguments{u"stash"_s, u"push"_s, u"--quiet"_s, u"-m"_s, message};
    if (repository.git({u"status"_s, u"--porcelain"_s}).contains(u"?? "_s)) {
        arguments << u"--include-untracked"_s;
    }
    repository.git(arguments);
}

QByteArray content(const TestRepository &repository, const QString &file)
{
    QFile opened(repository.path(file));
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : "missing"_ba;
}

/// The messages of the stashes, newest first. This fails while the only stash is being dropped, so wait for the left panel first.
QStringList stashes(const TestRepository &repository)
{
    return repository.git({u"stash"_s, u"list"_s, u"--format=%gs"_s}).split(u'\n', Qt::SkipEmptyParts);
}

QString status(const TestRepository &repository)
{
    return repository.git({u"status"_s, u"--porcelain"_s});
}

/// Waits until the left panel lists this many stashes, and opens their section.
void openStashes(const AppDriver &app, int count)
{
    const QString heading = u"Stashes (%1)"_s.arg(count);
    const auto shown = [&app, heading] {
        const auto *tree = app.find<QTreeWidget>(u"refsTree"_s);
        return tree && tree->model()->index(3, 0).data().toString() == heading;
    };
    QTRY_VERIFY(shown());
    QTRY_VERIFY(!app.selectedSubjects().isEmpty() || !app.selectedWorkingRows().isEmpty());
    // In an open section, the key would go to the first stash.
    if (count > 0 && !app.find<QTreeWidget>(u"refsTree"_s)->topLevelItem(3)->isExpanded()) {
        app.clickRef(heading);
        app.press(Qt::Key_Right);
    }
}

/// The visible rows of the diff's file list, with files indented below their heading.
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

QString confirmation(const AppDriver &app)
{
    const auto *box = app.find<QMessageBox>(u"confirmation"_s);
    return box ? box->text() + u'\n' + box->informativeText() : QString();
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

void chooseForStash(const AppDriver &app, const QString &stash, const QString &entry)
{
    app.openRefMenu(stash);
    QVERIFY2(app.enabledEntries(u"refMenu"_s).contains(entry), qPrintable(app.enabledEntries(u"refMenu"_s).join(u", "_s)));
    app.choose(u"refMenu"_s, entry);
}
}

void TestStash::selectingShowsChanges()
{
    const TestRepository repository = withFiles();
    repository.write(u"new.txt"_s, "new line\n");
    stashChange(repository, u"a.txt"_s, "changed\n", u"Work"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);

    app.clickRef(u"stash@{0}: On main: Work"_s);

    const QStringList expected{u"Stash: On main: Work"_s, u"  a.txt, modified"_s, u"Untracked files"_s, u"  new.txt, added"_s};
    QTRY_COMPARE(files(app), expected);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Second"_s});
    // The focus stays in the left panel, so that the arrow keys go to the next stash.
    QCOMPARE(QApplication::focusWidget(), app.find(u"refsTree"_s));
}

void TestStash::selectingAnythingElseEndsShowing()
{
    const TestRepository repository = withFiles();
    repository.git({u"tag"_s, u"v1"_s});
    stashChange(repository, u"a.txt"_s, "changed\n", u"Work"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);
    const QString stash = u"stash@{0}: On main: Work"_s;
    const QStringList stashFiles{u"Stash: On main: Work"_s, u"  a.txt, modified"_s};
    const QString commitFile = u"  Second.txt, added"_s;

    // The commit the stash was made on is already selected, so clicking it selects nothing new.
    app.clickRef(stash);
    QTRY_COMPARE(files(app), stashFiles);
    app.clickCommit(u"Second"_s);
    QTRY_COMPARE(files(app).value(1), commitFile);

    app.clickRef(stash);
    QTRY_COMPARE(files(app), stashFiles);
    app.clickRef(u"main"_s);
    QTRY_COMPARE(files(app).value(1), commitFile);

    app.clickRef(stash);
    QTRY_COMPARE(files(app), stashFiles);
    app.clickCommit(u"First"_s);
    QTRY_COMPARE(files(app).size(), 4);
    QCOMPARE(files(app).value(1), u"  First.txt, added"_s);
}

void TestStash::comparingEndsShowing()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "changed\n", u"Work"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);
    const QString stash = u"stash@{0}: On main: Work"_s;
    app.clickCommit(u"Second"_s);
    app.press(Qt::CTRL | Qt::Key_D);
    QTRY_VERIFY(app.shows(u"stopComparing"_s));

    // The stash was made on the selected commit, so the selection stays the same.
    app.clickRef(stash);
    QTRY_COMPARE(files(app).value(0), u"Stash: On main: Work"_s);
    QVERIFY(!app.shows(u"stopComparing"_s));

    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_D);
    QTRY_VERIFY(app.shows(u"stopComparing"_s));
    QTRY_VERIFY(files(app).value(0).startsWith(u"Diff with"_s));
}

void TestStash::showingSurvivesRefresh()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "changed\n", u"Work"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);
    app.clickRef(u"stash@{0}: On main: Work"_s);
    QTRY_COMPARE(files(app).value(1), u"  a.txt, modified"_s);

    stashChange(repository, u"b.txt"_s, "changed\n", u"Newer"_s);
    app.press(Qt::Key_F5);

    // Its number is another one by now.
    openStashes(app, 2);
    QCOMPARE(files(app), QStringList({u"Stash: On main: Work"_s, u"  a.txt, modified"_s}));

    repository.git({u"stash"_s, u"drop"_s, u"--quiet"_s, u"stash@{1}"_s});
    app.press(Qt::Key_F5);

    QTRY_COMPARE(files(app).value(1), u"  Second.txt, added"_s);
}

void TestStash::stashOnLostCommitIsShown()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "changed\n", u"Work"_s);
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"HEAD~1"_s});
    AppDriver app({repository.path()});
    openStashes(app, 1);

    app.clickRef(u"stash@{0}: On main: Work"_s);

    QTRY_COMPARE(files(app), QStringList({u"Stash: On main: Work"_s, u"  a.txt, modified"_s}));
}

void TestStash::stashes_data()
{
    QTest::addColumn<QString>("message");
    QTest::addColumn<bool>("untracked");
    QTest::addColumn<QString>("stash");
    QTest::addColumn<QString>("statusAfter");
    QTest::newRow("message") << u"Half done"_s << false << u"On main: Half done"_s << u"?? new.txt"_s;
    QTest::newRow("no message") << QString() << false << u"WIP on main: "_s << u"?? new.txt"_s;
    QTest::newRow("untracked files too") << u"--all of it"_s << true << u"On main: --all of it"_s << QString();
}

void TestStash::stashes()
{
    QFETCH(const QString, message);
    QFETCH(const bool, untracked);
    QFETCH(const QString, stash);
    QFETCH(const QString, statusAfter);
    const TestRepository repository = withFiles();
    repository.write(u"a.txt"_s, "changed\n");
    repository.write(u"new.txt"_s, "new\n");
    AppDriver app({repository.path()});
    openStashes(app, 0);

    app.press(stashKeys);
    QTRY_VERIFY(app.shows(u"stashDialog"_s));
    QTRY_VERIFY(app.find(u"stashMessage"_s)->hasFocus());
    QTest::keyClicks(app.find(u"stashMessage"_s), message);
    QCOMPARE(app.find<QCheckBox>(u"includeUntracked"_s)->isChecked(), false);
    if (untracked) {
        app.find<QCheckBox>(u"includeUntracked"_s)->click();
    }
    app.press(Qt::Key_Return);

    openStashes(app, 1);
    QVERIFY2(::stashes(repository).first().startsWith(stash), qPrintable(::stashes(repository).first()));
    QCOMPARE(status(repository), statusAfter);
    QCOMPARE(content(repository, u"a.txt"_s), "a\n");
    QCOMPARE(repository.git({u"show"_s, u"stash@{0}:a.txt"_s}), u"changed"_s);
}

void TestStash::cancelStashesNothing()
{
    const TestRepository repository = withFiles();
    repository.write(u"a.txt"_s, "changed\n");
    AppDriver app({repository.path()});
    openStashes(app, 0);

    app.press(stashKeys);
    QTRY_VERIFY(app.shows(u"stashDialog"_s));
    app.press(Qt::Key_Escape);

    QTRY_VERIFY(!app.shows(u"stashDialog"_s));
    QCOMPARE(::stashes(repository), QStringList());
    QCOMPARE(content(repository, u"a.txt"_s), "changed\n");
}

void TestStash::explainsNothingToStash()
{
    const TestRepository repository = withFiles();
    AppDriver app({repository.path()});
    openStashes(app, 0);

    app.press(stashKeys);
    QTRY_VERIFY(app.shows(u"stashDialog"_s));
    QVERIFY(app.find<QLabel>(u"stashProblem"_s)->text().contains(u"no uncommitted changes"_s));
    QVERIFY(!app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
    app.press(Qt::Key_Escape);

    // Untracked files alone can only be stashed if they are included.
    repository.write(u"new.txt"_s, "new\n");
    app.press(stashKeys);
    QTRY_VERIFY(app.shows(u"stashDialog"_s));
    QVERIFY(!app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
    app.find<QCheckBox>(u"includeUntracked"_s)->click();
    QVERIFY(app.find<QPushButton>(u"acceptButton"_s)->isEnabled());
    app.press(Qt::Key_Return);

    openStashes(app, 1);
    QCOMPARE(content(repository, u"new.txt"_s), "missing");
}

void TestStash::unfinishedMergeIsNotStashedAway()
{
    TestRepository repository = withFiles();
    repository.git({u"branch"_s, u"topic"_s, u"HEAD~1"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"merge"_s, u"--quiet"_s, u"--no-commit"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openStashes(app, 0);

    app.press(stashKeys);
    QTRY_VERIFY(app.shows(u"stashDialog"_s));
    app.press(Qt::Key_Return);

    QTRY_VERIFY2(failure(app).contains(u"unfinished"_s), qPrintable(failure(app)));
    QCOMPARE(::stashes(repository), QStringList());
    QCOMPARE(repository.id(u"MERGE_HEAD"_s), repository.id(u"topic"_s));
}

void TestStash::popsLatest()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "older\n", u"Older"_s);
    repository.write(u"new.txt"_s, "new\n");
    stashChange(repository, u"b.txt"_s, "newer\n", u"Newer"_s);
    AppDriver app({repository.path()});
    openStashes(app, 2);

    app.press(popKeys);

    QTRY_COMPARE(::stashes(repository), QStringList{u"On main: Older"_s});
    openStashes(app, 1);
    QCOMPARE(content(repository, u"a.txt"_s), "a\n");
    QCOMPARE(content(repository, u"b.txt"_s), "newer\n");
    QCOMPARE(content(repository, u"new.txt"_s), "new\n");
}

void TestStash::latestThatChangedIsNotPopped()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "older\n", u"Older"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);
    stashChange(repository, u"b.txt"_s, "newer\n", u"Newer"_s);

    app.press(popKeys);

    QTRY_VERIFY2(failure(app).contains(u"no longer the latest"_s), qPrintable(failure(app)));
    QCOMPARE(::stashes(repository), QStringList({u"On main: Newer"_s, u"On main: Older"_s}));
    QCOMPARE(status(repository), QString());
}

void TestStash::appliesChosen()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "older\n", u"Older"_s);
    stashChange(repository, u"b.txt"_s, "newer\n", u"Newer"_s);
    AppDriver app({repository.path()});
    openStashes(app, 2);

    chooseForStash(app, u"stash@{1}: On main: Older"_s, u"Apply Stash"_s);

    QTRY_COMPARE(content(repository, u"a.txt"_s), "older\n");
    QTRY_VERIFY(app.workingRows().first().contains(u"1 modified"_s));
    QCOMPARE(content(repository, u"b.txt"_s), "b\n");
    QCOMPARE(::stashes(repository).size(), 2);
}

void TestStash::popsChosen()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "older\n", u"Older"_s);
    stashChange(repository, u"b.txt"_s, "newer\n", u"Newer"_s);
    AppDriver app({repository.path()});
    openStashes(app, 2);

    chooseForStash(app, u"stash@{1}: On main: Older"_s, u"Pop Stash"_s);

    QTRY_COMPARE(::stashes(repository), QStringList{u"On main: Newer"_s});
    QCOMPARE(content(repository, u"a.txt"_s), "older\n");
    QCOMPARE(content(repository, u"b.txt"_s), "b\n");
}

void TestStash::restoresStagedState()
{
    const TestRepository repository = withFiles();
    repository.write(u"a.txt"_s, "staged\n");
    repository.git({u"add"_s, u"a.txt"_s});
    repository.write(u"a.txt"_s, "staged\nand more\n");
    stashChange(repository, u"b.txt"_s, "changed\n", u"Work"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);

    app.press(popKeys);

    openStashes(app, 0);
    QCOMPARE(::stashes(repository), QStringList());
    QCOMPARE(repository.git({u"show"_s, u":a.txt"_s}), u"staged"_s);
    QCOMPARE(content(repository, u"a.txt"_s), "staged\nand more\n");
    QCOMPARE(repository.git({u"diff"_s, u"--name-only"_s}), u"a.txt\nb.txt"_s);
}

void TestStash::keepsStagedWork()
{
    const TestRepository repository = withFiles();
    repository.write(u"a.txt"_s, "stashed\n");
    repository.git({u"add"_s, u"a.txt"_s});
    repository.git({u"stash"_s, u"push"_s, u"--quiet"_s});
    // The staged version of this file is nowhere else.
    repository.write(u"b.txt"_s, "staged\n");
    repository.git({u"add"_s, u"b.txt"_s});
    repository.write(u"b.txt"_s, "on disk\n");
    AppDriver app({repository.path()});
    openStashes(app, 1);

    app.press(popKeys);

    openStashes(app, 0);
    QCOMPARE(::stashes(repository), QStringList());
    QCOMPARE(content(repository, u"a.txt"_s), "stashed\n");
    QCOMPARE(content(repository, u"b.txt"_s), "on disk\n");
    QCOMPARE(repository.git({u"show"_s, u":b.txt"_s}), u"staged"_s);
}

void TestStash::dropsAfterConfirmation()
{
    const TestRepository repository = withFiles();
    repository.write(u"new.txt"_s, "new\n");
    stashChange(repository, u"a.txt"_s, "older\n", u"Older"_s);
    stashChange(repository, u"b.txt"_s, "newer\n", u"Newer"_s);
    AppDriver app({repository.path()});
    openStashes(app, 2);

    chooseForStash(app, u"stash@{1}: On main: Older"_s, u"Drop Stash…"_s);
    QTRY_VERIFY(confirmation(app).contains(u"Older"_s));
    QVERIFY2(confirmation(app).contains(u"2 files"_s), qPrintable(confirmation(app)));
    QVERIFY(confirmation(app).contains(u"a.txt"_s));
    QVERIFY(confirmation(app).contains(u"new.txt"_s));
    QVERIFY(!confirmation(app).contains(u"b.txt"_s));
    QCOMPARE(::stashes(repository).size(), 2);
    app.find<QPushButton>(u"confirmButton"_s)->click();

    QTRY_COMPARE(::stashes(repository), QStringList{u"On main: Newer"_s});
    openStashes(app, 1);
    QCOMPARE(status(repository), QString());
}

void TestStash::cancelIsDefaultForDropping_data()
{
    QTest::addColumn<int>("key");
    QTest::newRow("Enter") << int(Qt::Key_Return);
    QTest::newRow("Escape") << int(Qt::Key_Escape);
}

void TestStash::cancelIsDefaultForDropping()
{
    QFETCH(const int, key);
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "changed\n", u"Work"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);
    const QString before = repository.id(u"stash@{0}"_s);

    chooseForStash(app, u"stash@{0}: On main: Work"_s, u"Drop Stash…"_s);
    QTRY_VERIFY(app.shows(u"confirmation"_s));
    app.press(QKeySequence(key));

    QTRY_VERIFY(!app.shows(u"confirmation"_s));
    QCOMPARE(repository.id(u"stash@{0}"_s), before);
}

void TestStash::conflictKeepsStash_data()
{
    QTest::addColumn<bool>("staged");
    QTest::newRow("unstaged changes") << false;
    QTest::newRow("staged changes") << true;
}

void TestStash::conflictKeepsStash()
{
    QFETCH(const bool, staged);
    TestRepository repository = withFiles();
    repository.write(u"a.txt"_s, "stashed\n");
    if (staged) {
        repository.git({u"add"_s, u"a.txt"_s});
    }
    repository.git({u"stash"_s, u"push"_s, u"--quiet"_s, u"-m"_s, u"Work"_s});
    repository.write(u"a.txt"_s, "committed\n");
    repository.commit(u"Third"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);

    app.press(popKeys);

    QTRY_VERIFY2(failure(app).contains(u"The stash was kept"_s), qPrintable(failure(app)));
    QVERIFY(failure(app).contains(u"conflicts"_s));
    QVERIFY(failure(app).contains(u"a.txt"_s));
    app.press(Qt::Key_Escape);
    QCOMPARE(::stashes(repository), QStringList{u"On main: Work"_s});
    QVERIFY(content(repository, u"a.txt"_s).contains("<<<<<<<"));
    QTRY_VERIFY(app.shows(u"operationNotice"_s));
    QTRY_VERIFY2(app.workingRows().first().contains(u"1 conflicted"_s), qPrintable(app.workingRows().first()));
    app.clickCommit(u"Working directory"_s);
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_COMPARE(files(app).value(1), u"  a.txt, conflicted"_s);
}

void TestStash::unresolvedConflictsComeFirst()
{
    TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "stashed\n", u"Work"_s);
    repository.write(u"a.txt"_s, "committed\n");
    repository.commit(u"Third"_s);
    AppDriver app({repository.path()});
    openStashes(app, 1);
    app.press(popKeys);
    QTRY_VERIFY(!failure(app).isEmpty());
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(failure(app).isEmpty());
    const QByteArray before = content(repository, u"a.txt"_s);

    app.press(popKeys);

    QTRY_VERIFY2(failure(app).contains(u"unresolved conflicts"_s), qPrintable(failure(app)));
    QCOMPARE(content(repository, u"a.txt"_s), before);
    QCOMPARE(::stashes(repository).size(), 1);
}

void TestStash::overlappingChangesStopPop()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "stashed\n", u"Work"_s);
    repository.write(u"a.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    openStashes(app, 1);

    app.press(popKeys);

    QTRY_VERIFY2(failure(app).contains(u"The stash was kept"_s), qPrintable(failure(app)));
    QVERIFY(!failure(app).contains(u"conflicts"_s));
    QCOMPARE(content(repository, u"a.txt"_s), "mine\n");
    QCOMPARE(::stashes(repository).size(), 1);
}

void TestStash::untrackedFileIsNotOverwritten()
{
    const TestRepository repository = withFiles();
    repository.write(u"new.txt"_s, "stashed\n");
    stashChange(repository, u"a.txt"_s, "stashed\n", u"Work"_s);
    repository.write(u"new.txt"_s, "mine\n");
    AppDriver app({repository.path()});
    openStashes(app, 1);

    app.press(popKeys);

    QTRY_VERIFY2(failure(app).contains(u"new.txt"_s), qPrintable(failure(app)));
    // Nothing at all was restored, so popping again works once the file is out of the way.
    QCOMPARE(content(repository, u"new.txt"_s), "mine\n");
    QCOMPARE(content(repository, u"a.txt"_s), "a\n");
    QCOMPARE(::stashes(repository).size(), 1);
}

void TestStash::shiftedStashIsFound_data()
{
    QTest::addColumn<QString>("entry");
    QTest::newRow("apply") << u"Apply Stash"_s;
    QTest::newRow("pop") << u"Pop Stash"_s;
    QTest::newRow("drop") << u"Drop Stash…"_s;
}

void TestStash::shiftedStashIsFound()
{
    QFETCH(const QString, entry);
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "older\n", u"Older"_s);
    stashChange(repository, u"b.txt"_s, "newer\n", u"Newer"_s);
    AppDriver app({repository.path()});
    openStashes(app, 2);
    // The app still shows Newer as stash@{0}, but that is now Newest.
    stashChange(repository, u"Second.txt"_s, "newest\n", u"Newest"_s);

    chooseForStash(app, u"stash@{0}: On main: Newer"_s, entry);
    if (entry.startsWith(u"Drop"_s)) {
        QTRY_VERIFY(app.shows(u"confirmation"_s));
        app.find<QPushButton>(u"confirmButton"_s)->click();
    }

    const bool applies = !entry.startsWith(u"Drop"_s);
    QStringList left{u"On main: Newest"_s, u"On main: Newer"_s, u"On main: Older"_s};
    if (!entry.startsWith(u"Apply"_s)) {
        left.removeAt(1);
    }
    QTRY_COMPARE(::stashes(repository), left);
    openStashes(app, left.size());
    QCOMPARE(content(repository, u"b.txt"_s), applies ? "newer\n" : "b\n");
    QCOMPARE(content(repository, u"a.txt"_s), "a\n");
    QCOMPARE(status(repository), applies ? u" M b.txt"_s : QString());
}

void TestStash::vanishedStashIsNotReplacedByAnother_data()
{
    shiftedStashIsFound_data();
}

void TestStash::vanishedStashIsNotReplacedByAnother()
{
    QFETCH(const QString, entry);
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "older\n", u"Older"_s);
    stashChange(repository, u"b.txt"_s, "newer\n", u"Newer"_s);
    AppDriver app({repository.path()});
    openStashes(app, 2);

    if (entry.startsWith(u"Drop"_s)) {
        chooseForStash(app, u"stash@{0}: On main: Newer"_s, entry);
        QTRY_VERIFY(app.shows(u"confirmation"_s));
        repository.git({u"stash"_s, u"drop"_s, u"--quiet"_s});
        app.find<QPushButton>(u"confirmButton"_s)->click();
    } else {
        repository.git({u"stash"_s, u"drop"_s, u"--quiet"_s});
        chooseForStash(app, u"stash@{0}: On main: Newer"_s, entry);
    }

    QTRY_VERIFY2(failure(app).contains(u"no longer exists"_s), qPrintable(failure(app)));
    QCOMPARE(::stashes(repository), QStringList{u"On main: Older"_s});
    QCOMPARE(status(repository), QString());
}

void TestStash::stashDroppedByMistakeIsPutBack()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "changed\n", u"Work"_s);
    repository.write(u"b.txt"_s, "changed\n");
    const QString other = repository.git({u"stash"_s, u"create"_s, u"Other"_s});
    repository.git({u"checkout"_s, u"--quiet"_s, u"--"_s, u"b.txt"_s});
    // Another program stashes something at the last moment, when Git is already about to drop stash@{0}.
    const QString folder = newTemporaryDirectory();
    QFile wrapper(folder + u"/git"_s);
    QVERIFY(wrapper.open(QIODevice::WriteOnly));
    const QString git = QStandardPaths::findExecutable(u"git"_s);
    wrapper.write(u"#!/bin/sh\ncase \" $* \" in *' stash drop '*) '%1' stash store -m 'On main: Other' %2 ;; esac\nexec '%1' \"$@\"\n"_s.arg(git, other).toUtf8());
    wrapper.close();
    QVERIFY(wrapper.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    const QByteArray path = qgetenv("PATH");
    const auto restorePath = qScopeGuard([path] {
        qputenv("PATH", path);
    });
    AppDriver app({repository.path()});
    openStashes(app, 1);
    chooseForStash(app, u"stash@{0}: On main: Work"_s, u"Drop Stash…"_s);
    QTRY_VERIFY(app.shows(u"confirmation"_s));
    qputenv("PATH", QByteArray(folder.toUtf8() + ':' + path));

    app.find<QPushButton>(u"confirmButton"_s)->click();

    QTRY_VERIFY2(failure(app).contains(u"at the same moment"_s), qPrintable(failure(app)));
    QCOMPARE(::stashes(repository), QStringList({u"On main: Other"_s, u"On main: Work"_s}));
    QCOMPARE(repository.id(u"stash@{0}"_s), other);
}

void TestStash::bareRepositoryOnlyShows()
{
    const TestRepository repository = withFiles();
    stashChange(repository, u"a.txt"_s, "changed\n", u"Work"_s);
    repository.git({u"config"_s, u"core.bare"_s, u"true"_s});
    AppDriver app({repository.path(u".git"_s)});
    openStashes(app, 1);

    app.openRefMenu(u"stash@{0}: On main: Work"_s);

    QCOMPARE(app.enabledEntries(u"refMenu"_s), QStringList());
    app.press(Qt::Key_Escape);
    QTRY_COMPARE(files(app).value(1), u"  a.txt, modified"_s);
    QVERIFY(!app.menuItem(u"Commands"_s, u"Stash Changes…"_s)->isEnabled());
    QVERIFY(!app.menuItem(u"Commands"_s, u"Pop Latest Stash"_s)->isEnabled());
}

APP_TEST_MAIN(TestStash)
#include "test_stash.moc"
