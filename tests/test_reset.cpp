#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>

using namespace Qt::StringLiterals;

class TestReset : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void softKeepsChangesStaged();
    void mixedIsTheDefaultAndKeepsFiles();
    void explainsEachMode();
    void statesWhichCommitsLeave();
    void movingForwardLeavesNothing();
    void detachedHeadMovesNoBranch();
    void hardResetSaysWhatIsLost();
    void hardResetAsksEvenIfNothingIsLost();
    void cancellingChangesNothing_data();
    void cancellingChangesNothing();
    void namesUntrackedFilesInTheWay();
    void leavesSubmoduleContentsAlone();
    void changesMadeSinceConfirmationAreNotLost_data();
    void changesMadeSinceConfirmationAreNotLost();
    void confirmedFilesEditedAgainAreNotLost_data();
    void confirmedFilesEditedAgainAreNotLost();
    void refusesIfHeadHasMoved();
    void refusesDuringMerge();
    void isOfferedOnlyWhereItApplies();
};

namespace
{
/// "Commit 1" to "Commit 3" on main, of which "Commit 2" is also on the branch other. shared.txt has the commit's number.
TestRepository threeCommits()
{
    TestRepository repository;
    repository.write(u".gitignore"_s, "*.ignored\n");
    repository.write(u"kept.txt"_s, "base\n");
    for (const auto &number : {u"1"_s, u"2"_s, u"3"_s}) {
        repository.write(u"shared.txt"_s, number.toUtf8() + '\n');
        repository.commit(u"Commit "_s + number);
        if (number == u"2"_s) {
            repository.git({u"branch"_s, u"other"_s});
        }
    }
    return repository;
}

QByteArray content(const TestRepository &repository, const QString &file)
{
    QFile opened(repository.path(file));
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : "missing"_ba;
}

QString status(const TestRepository &repository)
{
    return repository.git({u"status"_s, u"--porcelain"_s});
}

QString staged(const TestRepository &repository)
{
    return repository.git({u"diff"_s, u"--cached"_s, u"--name-only"_s});
}

/// Waits for the commits and refs, then chooses the commit menu's entry for resetting.
void openReset(const AppDriver &app, const QString &subject, const QString &entry = u"Reset Current Branch to Here…"_s)
{
    QTRY_VERIFY(app.commitIndex(subject).isValid());
    const auto *tree = app.find<QAbstractItemView>(u"refsTree"_s);
    QTRY_VERIFY(tree->model()->rowCount() > 0);
    QTRY_VERIFY(!app.selectedSubjects().isEmpty() || !app.selectedWorkingRows().isEmpty());
    app.openCommitMenu(subject);
    QVERIFY2(app.enabledEntries(u"commitMenu"_s).contains(entry), qPrintable(app.enabledEntries(u"commitMenu"_s).join(u'\n')));
    app.choose(u"commitMenu"_s, entry);
    QTRY_VERIFY(app.shows(u"resetDialog"_s));
}

void choose(const AppDriver &app, const QString &mode)
{
    app.find<QRadioButton>(mode)->click();
    app.find<QPushButton>(u"acceptButton"_s)->click();
}

/// All text in the dialog, including the items of its lists.
QString dialogText(const AppDriver &app)
{
    QStringList text;
    const auto *dialog = app.find(u"resetDialog"_s);
    for (const auto *label : dialog->findChildren<QLabel *>()) {
        text << label->text();
    }
    for (const auto *list : dialog->findChildren<QListWidget *>()) {
        for (int row = 0; row < list->count(); ++row) {
            text << list->item(row)->text();
        }
    }
    return text.join(u'\n');
}

QStringList items(const AppDriver &app, const QString &list)
{
    QStringList texts;
    if (const auto *widget = app.find<QListWidget>(list)) {
        for (int row = 0; row < widget->count(); ++row) {
            texts << widget->item(row)->text();
        }
    }
    return texts;
}

void confirm(const AppDriver &app)
{
    auto *button = app.find<QPushButton>(u"confirmButton"_s);
    QVERIFY(button);
    button->click();
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}
}

void TestReset::softKeepsChangesStaged()
{
    const TestRepository repository = threeCommits();
    const QString target = repository.id(u"main~2"_s);
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s);
    choose(app, u"softReset"_s);

    QTRY_COMPARE(repository.id(u"main"_s), target);
    QCOMPARE(repository.git({u"branch"_s, u"--show-current"_s}), u"main"_s);
    QVERIFY(staged(repository).contains(u"shared.txt"_s));
    QCOMPARE(content(repository, u"shared.txt"_s), "3\n");
}

void TestReset::mixedIsTheDefaultAndKeepsFiles()
{
    const TestRepository repository = threeCommits();
    const QString target = repository.id(u"main~2"_s);
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s);
    app.press(Qt::Key_Return);

    QTRY_COMPARE(repository.id(u"main"_s), target);
    QTRY_VERIFY(status(repository).contains(u"shared.txt"_s));
    QCOMPARE(staged(repository), QString());
    QCOMPARE(content(repository, u"shared.txt"_s), "3\n");
}

void TestReset::explainsEachMode()
{
    const TestRepository repository = threeCommits();
    repository.write(u"shared.txt"_s, "mine\n");
    repository.write(u"untracked.txt"_s, "mine\n");
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s);

    for (const auto &[mode, explanation] :
         {std::pair{u"softReset"_s, u"stay staged"_s}, {u"mixedReset"_s, u"nothing is staged"_s}, {u"hardReset"_s, u"lost for good"_s}}) {
        const QString text = app.find<QRadioButton>(mode)->accessibleDescription();
        QVERIFY2(text.contains(explanation), qPrintable(text));
        QVERIFY(dialogText(app).contains(text));
    }
    QCOMPARE(items(app, u"lostFiles"_s), QStringList(u"shared.txt"_s));
}

void TestReset::statesWhichCommitsLeave()
{
    const TestRepository repository = threeCommits();
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s);

    const QString text = dialogText(app);
    QVERIFY2(text.contains(u"“main”"_s) && text.contains(u"2 commits leave the branch"_s), qPrintable(text));
    QVERIFY2(text.contains(u"1 of them is on no other branch or tag, and will be lost"_s), qPrintable(text));
    const QStringList commits = items(app, u"leavingCommits"_s);
    QCOMPARE(commits.size(), 2);
    QVERIFY2(commits[0].contains(u"Commit 3"_s) && commits[0].contains(u"will be lost"_s), qPrintable(commits[0]));
    QVERIFY2(commits[1].contains(u"Commit 2"_s) && !commits[1].contains(u"will be lost"_s), qPrintable(commits[1]));
}

void TestReset::movingForwardLeavesNothing()
{
    const TestRepository repository = threeCommits();
    repository.git({u"branch"_s, u"ahead"_s});
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"main~1"_s});
    AppDriver app({repository.path()});

    openReset(app, u"Commit 3"_s);

    QVERIFY2(dialogText(app).contains(u"No commits leave the branch"_s), qPrintable(dialogText(app)));
    QVERIFY(!app.shows(u"leavingCommits"_s));
}

void TestReset::detachedHeadMovesNoBranch()
{
    TestRepository repository = threeCommits();
    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s});
    repository.commit(u"On no branch"_s);
    const QString main = repository.id(u"main"_s);
    const QString target = repository.id(u"main~2"_s);
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s, u"Reset Detached HEAD to Here…"_s);
    const QString text = dialogText(app);
    QVERIFY2(text.contains(u"no branch is moved"_s), qPrintable(text));
    QVERIFY2(!text.contains(u"leave the branch"_s) && text.contains(u"3 commits leave HEAD"_s), qPrintable(text));
    QVERIFY2(text.contains(u"1 of them is on no branch or tag"_s), qPrintable(text));
    choose(app, u"hardReset"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    QVERIFY2(app.confirmation().contains(u"No branch is moved"_s), qPrintable(app.confirmation()));
    QVERIFY2(app.confirmation().contains(u"1 commit is on no branch or tag"_s), qPrintable(app.confirmation()));
    confirm(app);

    QTRY_COMPARE(repository.id(), target);
    QCOMPARE(repository.git({u"branch"_s, u"--show-current"_s}), QString());
    QCOMPARE(repository.id(u"main"_s), main);
}

void TestReset::hardResetSaysWhatIsLost()
{
    const TestRepository repository = threeCommits();
    const QString target = repository.id(u"main~2"_s);
    repository.write(u"shared.txt"_s, "mine\n");
    repository.write(u"staged.txt"_s, "mine\n");
    repository.git({u"add"_s, u"staged.txt"_s});
    repository.write(u"untracked.txt"_s, "mine\n");
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s);
    choose(app, u"hardReset"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    QVERIFY(repository.id(u"main"_s) != target);
    const QString text = app.confirmation();
    QVERIFY2(text.contains(u"“main”"_s), qPrintable(text));
    QVERIFY2(text.contains(u"2 files"_s) && text.contains(u"shared.txt"_s) && text.contains(u"staged.txt"_s), qPrintable(text));
    QVERIFY2(!text.contains(u"untracked.txt"_s), qPrintable(text));
    // Commit 2 is still on the branch other.
    QVERIFY2(text.contains(u"1 commit is on no other branch or tag"_s) && text.contains(u"Commit 3"_s) && !text.contains(u"Commit 2"_s), qPrintable(text));
    confirm(app);

    QTRY_COMPARE(repository.id(u"main"_s), target);
    QTRY_COMPARE(status(repository), u"?? untracked.txt"_s);
    QCOMPARE(repository.git({u"branch"_s, u"--show-current"_s}), u"main"_s);
    QCOMPARE(content(repository, u"shared.txt"_s), "1\n");
    QTRY_COMPARE(app.subjects(), QStringList({u"Commit 2"_s, u"Commit 1"_s}));
}

void TestReset::hardResetAsksEvenIfNothingIsLost()
{
    const TestRepository repository = threeCommits();
    repository.git({u"tag"_s, u"safe"_s});
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s);
    choose(app, u"hardReset"_s);

    QTRY_VERIFY2(app.confirmation().contains(u"No uncommitted changes and no commits will be lost"_s), qPrintable(app.confirmation()));
}

void TestReset::cancellingChangesNothing_data()
{
    QTest::addColumn<bool>("atConfirmation");
    QTest::addColumn<int>("key");
    QTest::newRow("dialog, Escape") << false << int(Qt::Key_Escape);
    QTest::newRow("confirmation, Escape") << true << int(Qt::Key_Escape);
    QTest::newRow("confirmation, Enter") << true << int(Qt::Key_Return);
}

void TestReset::cancellingChangesNothing()
{
    QFETCH(const bool, atConfirmation);
    QFETCH(const int, key);
    const TestRepository repository = threeCommits();
    repository.write(u"shared.txt"_s, "mine\n");
    repository.write(u"staged.txt"_s, "mine\n");
    repository.git({u"add"_s, u"staged.txt"_s});
    const QString before = status(repository);
    const QString main = repository.id(u"main"_s);
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s);
    if (atConfirmation) {
        choose(app, u"hardReset"_s);
        QTRY_VERIFY(!app.confirmation().isEmpty());
    }
    app.press(Qt::Key(key));

    QTRY_VERIFY(!QApplication::activeModalWidget());
    // Were a change running, this would be disabled.
    QVERIFY(app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());
    QCOMPARE(repository.id(u"main"_s), main);
    QCOMPARE(status(repository), before);
    QCOMPARE(content(repository, u"shared.txt"_s), "mine\n");
}

void TestReset::namesUntrackedFilesInTheWay()
{
    TestRepository repository = threeCommits();
    repository.write(u"added.txt"_s, "theirs\n");
    repository.write(u"built.ignored"_s, "theirs\n");
    repository.write(u"folder/inside.txt"_s, "theirs\n");
    repository.write(u"file"_s, "theirs\n");
    repository.git({u"add"_s, u"--force"_s, u"built.ignored"_s});
    repository.commit(u"Adds files"_s);
    repository.git({u"branch"_s, u"adds"_s});
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"main~1"_s});
    repository.write(u"added.txt"_s, "mine\n");
    repository.write(u"built.ignored"_s, "mine\n");
    repository.write(u"folder"_s, "mine\n");
    repository.write(u"file/inside.txt"_s, "mine\n");
    repository.write(u"elsewhere.txt"_s, "mine\n");
    repository.write(u"other.ignored"_s, "mine\n");
    AppDriver app({repository.path()});

    openReset(app, u"Adds files"_s);
    const QStringList files = items(app, u"lostFiles"_s);
    QCOMPARE(files.size(), 4);
    choose(app, u"hardReset"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    const QString text = app.confirmation();
    for (const auto &file : {u"added.txt"_s, u"built.ignored"_s, u"folder"_s, u"file/inside.txt"_s}) {
        QVERIFY2(files.join(u'\n').contains(file + u" (untracked"_s), qPrintable(files.join(u'\n')));
        QVERIFY2(text.contains(file + u" (untracked"_s), qPrintable(text));
    }
    confirm(app);

    // Git replaced exactly what was listed.
    QTRY_COMPARE(repository.id(u"main"_s), repository.id(u"adds"_s));
    QTRY_COMPARE(status(repository), u"?? elsewhere.txt"_s);
    QCOMPARE(content(repository, u"elsewhere.txt"_s), "mine\n");
    QCOMPARE(content(repository, u"other.ignored"_s), "mine\n");
}

void TestReset::leavesSubmoduleContentsAlone()
{
    TestRepository repository = threeCommits();
    const TestRepository source = Fixtures::linear();
    repository.git({u"-c"_s, u"protocol.file.allow=always"_s, u"submodule"_s, u"--quiet"_s, u"add"_s, source.path(), u"module"_s});
    repository.commit(u"Add submodule"_s);
    repository.git({u"config"_s, u"submodule.recurse"_s, u"true"_s});
    const QString file = QDir(source.path()).entryList(QDir::Files).constFirst();
    repository.write(u"module/"_s + file, "mine\n");
    repository.write(u"kept.txt"_s, "mine\n");
    AppDriver app({repository.path()});

    openReset(app, u"Add submodule"_s);
    QCOMPARE(items(app, u"lostFiles"_s), QStringList(u"kept.txt"_s));
    choose(app, u"hardReset"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    confirm(app);

    QTRY_COMPARE(content(repository, u"kept.txt"_s), "base\n");
    QCOMPARE(content(repository, u"module/"_s + file), "mine\n");
}

void TestReset::changesMadeSinceConfirmationAreNotLost_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("shown");
    QTest::newRow("tracked") << u"kept.txt"_s << u"kept.txt"_s;
    QTest::newRow("untracked, in the way") << u"gone.txt"_s << u"gone.txt"_s;
    QTest::newRow("unusual name") << u"two\nlines"_s << u"two\\nlines"_s;
}

void TestReset::changesMadeSinceConfirmationAreNotLost()
{
    QFETCH(const QString, file);
    QFETCH(const QString, shown);
    TestRepository repository = threeCommits();
    repository.write(u"gone.txt"_s, "theirs\n");
    repository.write(u"two\nlines"_s, "theirs\n");
    repository.commit(u"Has file"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"gone.txt"_s});
    repository.commit(u"Removes file"_s);
    const QString main = repository.id(u"main"_s);
    repository.write(u"shared.txt"_s, "mine\n");
    AppDriver app({repository.path()});

    openReset(app, u"Has file"_s);
    choose(app, u"hardReset"_s);
    QTRY_VERIFY(!app.confirmation().isEmpty());
    repository.write(file, "written meanwhile\n");
    confirm(app);

    QTRY_VERIFY2(failure(app).contains(shown), qPrintable(failure(app)));
    QCOMPARE(repository.id(u"main"_s), main);
    QCOMPARE(content(repository, file), "written meanwhile\n");
    QCOMPARE(content(repository, u"shared.txt"_s), "mine\n");
}

void TestReset::refusesIfHeadHasMoved()
{
    const TestRepository repository = threeCommits();
    const QString main = repository.id(u"main"_s);
    const QString other = repository.id(u"other"_s);
    AppDriver app({repository.path()});

    openReset(app, u"Commit 1"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"other"_s});
    choose(app, u"softReset"_s);

    QTRY_VERIFY2(failure(app).contains(u"HEAD has changed"_s), qPrintable(failure(app)));
    QCOMPARE(repository.id(u"main"_s), main);
    QCOMPARE(repository.id(u"other"_s), other);
}

void TestReset::refusesDuringMerge()
{
    const TestRepository repository = Fixtures::merged();
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s, u"main~1"_s});
    repository.git({u"merge"_s, u"--quiet"_s, u"--no-commit"_s, u"feature"_s});
    const QString main = repository.id(u"main"_s);
    AppDriver app({repository.path()});

    openReset(app, u"Base"_s);
    choose(app, u"mixedReset"_s);

    QTRY_VERIFY2(failure(app).contains(u"unfinished"_s), qPrintable(failure(app)));
    QCOMPARE(repository.id(u"main"_s), main);
    QCOMPARE(repository.id(u"MERGE_HEAD"_s), repository.id(u"feature"_s));
}

void TestReset::isOfferedOnlyWhereItApplies()
{
    const TestRepository repository = threeCommits();
    const QString bare = newTemporaryDirectory() + u"/bare.git"_s;
    repository.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, repository.path(), bare});
    const QString entry = u"Reset Current Branch to Here…"_s;
    {
        AppDriver app({repository.path()});
        QTRY_VERIFY(!app.workingRows().isEmpty());
        app.openCommitMenu(u"Working directory"_s);
        QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(entry));
        app.press(Qt::Key_Escape);
    }
    AppDriver app({bare});
    QTRY_COMPARE(app.subjects().size(), 3);
    app.openCommitMenu(u"Commit 1"_s);
    QVERIFY(app.disabledEntries(u"commitMenu"_s).contains(entry));
}

void TestReset::confirmedFilesEditedAgainAreNotLost_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<bool>("onlyStaged");
    QTest::newRow("changed file") << u"shared.txt"_s << false;
    QTest::newRow("staged contents") << u"shared.txt"_s << true;
    QTest::newRow("untracked file in the way") << u"gone.txt"_s << false;
}

void TestReset::confirmedFilesEditedAgainAreNotLost()
{
    QFETCH(const QString, file);
    QFETCH(const bool, onlyStaged);
    TestRepository repository = threeCommits();
    repository.write(u"gone.txt"_s, "theirs\n");
    repository.commit(u"Has file"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"gone.txt"_s});
    repository.commit(u"Removes file"_s);
    const QString main = repository.id(u"main"_s);
    repository.write(u"other version"_s, "written meanwhile\n");
    const QString otherVersion = repository.git({u"hash-object"_s, u"-w"_s, u"other version"_s});
    repository.write(u"shared.txt"_s, "mine\n");
    repository.git({u"add"_s, u"shared.txt"_s});
    repository.write(u"gone.txt"_s, "mine\n");
    AppDriver app({repository.path()});

    openReset(app, u"Has file"_s);
    choose(app, u"hardReset"_s);
    QTRY_VERIFY(app.confirmation().contains(file));
    if (onlyStaged) {
        repository.git({u"update-index"_s, u"--cacheinfo"_s, u"100644,"_s + otherVersion + u',' + file});
    } else {
        repository.write(file, "MINE\n"); // Even of the same length.
    }
    confirm(app);

    QTRY_VERIFY2(failure(app).contains(file), qPrintable(failure(app)));
    QCOMPARE(repository.id(u"main"_s), main);
    QCOMPARE(content(repository, file), onlyStaged ? "mine\n" : "MINE\n");
    if (onlyStaged) {
        QCOMPARE(repository.git({u"rev-parse"_s, u":"_s + file}), otherVersion);
    }
}

APP_TEST_MAIN(TestReset)
#include "test_reset.moc"
