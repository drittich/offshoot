#include "app/application.h"
#include "app/commandregistry.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

using namespace Qt::StringLiterals;

namespace
{
const QString unstagedList = u"unstagedFiles"_s;
const QString stagedList = u"stagedFiles"_s;

QTreeWidget *tree(const AppDriver &app, const QString &list)
{
    const QWidget *panel = app.find(list);
    return panel ? panel->findChild<QTreeWidget *>(u"fileList"_s) : nullptr;
}

/// The files shown in one of the two lists, as a screen reader gives them.
QStringList files(const AppDriver &app, const QString &list, bool selectedOnly = false)
{
    QStringList rows;
    if (auto *view = tree(app, list)) {
        for (QTreeWidgetItemIterator it(view, QTreeWidgetItemIterator::NotHidden | QTreeWidgetItemIterator::Selectable); *it; ++it) {
            if (!selectedOnly || (*it)->isSelected()) {
                rows << (*it)->data(0, Qt::AccessibleTextRole).toString();
            }
        }
    }
    return rows;
}

QStringList unstaged(const AppDriver &app)
{
    return files(app, unstagedList);
}

QStringList staged(const AppDriver &app)
{
    return files(app, stagedList);
}

void clickFile(const AppDriver &app, const QString &list, const QString &name, Qt::KeyboardModifiers modifiers = {}, Qt::MouseButton button = Qt::LeftButton)
{
    auto *view = tree(app, list);
    QVERIFY(view);
    const QList<QTreeWidgetItem *> items = view->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
    QVERIFY2(!items.isEmpty(), qPrintable(u"The list has no file "_s + name));
    view->scrollToItem(items.first());
    const QPoint position = view->visualItemRect(items.first()).center();
    QTest::mouseClick(view->viewport(), button, modifiers, position);
    if (button == Qt::RightButton) {
        QContextMenuEvent event(QContextMenuEvent::Mouse, position, view->viewport()->mapToGlobal(position));
        QApplication::sendEvent(view->viewport(), &event);
    }
}

/// The last lines of the diff shown.
bool diffEndsWith(const AppDriver &app, const QString &text)
{
    const auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    return view && view->toPlainText().trimmed().endsWith(text);
}

QString labelText(const AppDriver &app, const QString &name)
{
    const auto *label = app.find<QLabel>(name);
    return label ? label->text() : QString();
}

QPlainTextEdit *message(const AppDriver &app)
{
    return app.find<QPlainTextEdit>(u"commitMessage"_s);
}

bool isEnabled(const AppDriver &app, const QString &button)
{
    const auto *found = app.find<QAbstractButton>(button);
    return found && found->isEnabled();
}

QString status(const TestRepository &repository)
{
    return repository.git({u"status"_s, u"--porcelain"_s, u"--untracked-files=all"_s});
}

/// Opens the Commit window from the main one and waits until it can be used.
void openCommitWindow(const AppDriver &app)
{
    QTRY_VERIFY(!app.workingRows().isEmpty());
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(app.shows(u"commitWindow"_s));
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
    QTRY_VERIFY(!unstaged(app).isEmpty() || !staged(app).isEmpty() || !labelText(app, u"commitHint"_s).isEmpty()
                || isEnabled(app, u"commit"_s));
}

void typeMessage(const AppDriver &app, const QString &text)
{
    app.press(Qt::CTRL | Qt::Key_4);
    message(app)->selectAll();
    message(app)->insertPlainText(text);
}

QString lastMessage(const TestRepository &repository)
{
    return repository.git({u"log"_s, u"-1"_s, u"--format=%B"_s}).trimmed();
}

/// What the failure dialog says: the explanation, then the command and its output.
QString failure(const AppDriver &app)
{
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return output ? labelText(app, u"failureMessage"_s) + u'\n' + output->toPlainText() : QString();
}

/// Ends the event loop by itself if the program doesn't end first, so that a test can't hang.
constexpr int stillRunning = 1;
int runFor(int milliseconds)
{
    QTimer::singleShot(milliseconds, qApp, [] {
        QCoreApplication::exit(stillRunning);
    });
    return QApplication::exec();
}

bool hasFocusIn(const QWidget *widget)
{
    const QWidget *focused = QApplication::focusWidget();
    return widget && focused && (widget == focused || widget->isAncestorOf(focused));
}
}

class TestCommitWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void showsUnstagedAndStagedFiles();
    void keysFocusEachPart();
    void stagesAndUnstagesSelectedFiles();
    void stagesAndUnstagesEveryKindOfChange();
    void unstagesBeforeTheFirstCommit();
    void stageAllLeavesConflictsAndFilteredFiles();
    void selectionMovesOnAfterStaging();
    void lettersAreTypedInTheMessage();
    void ignoresUntrackedFiles();
    void movesBetweenFiles();
    void refreshReadsFilesAgain();
    void commitsWhatIsStaged();
    void commitsFirstCommit();
    void needsStagedFilesAndMessage();
    void concludesMergeWithoutChanges();
    void failingHookKeepsMessageAndStaging();
    void refusesIfHeadHasMoved();
    void hooksAndSigningApply();
    void templateFillsTheMessage();
    void unreadableTemplateIsReported();
    void detachedHeadIsFlagged();
    void bareRepositoryHasNoCommitWindow();
    void shortcutsBelongToTheActiveWindow();
    void viewerCommandsWorkInBothWindows();
    void openingAgainShowsTheSameWindow();
    void closesWithTheRepository();
    void closingWaitsForTheCommit();
    void closingWindowsEndsTheProgramOnlyWithTheMainOne();
};

void TestCommitWindow::showsUnstagedAndStagedFiles()
{
    TestRepository repository;
    repository.write(u"both"_s, "one\n");
    repository.commit(u"First"_s);
    repository.write(u"both"_s, "two\n");
    repository.git({u"add"_s, u"both"_s});
    repository.write(u"both"_s, "three\n");
    repository.write(u"new"_s, "new\n");
    AppDriver app({repository.path()});

    openCommitWindow(app);

    QTRY_COMPARE(unstaged(app), QStringList({u"both, modified"_s, u"new, untracked"_s}));
    QCOMPARE(staged(app), QStringList{u"both, modified"_s});
    QTRY_VERIFY(diffEndsWith(app, u"-two\n+three"_s));
    clickFile(app, stagedList, u"both"_s);
    QTRY_VERIFY(diffEndsWith(app, u"-one\n+two"_s));
    clickFile(app, unstagedList, u"new"_s);
    QTRY_VERIFY(diffEndsWith(app, u"+new"_s));
    QVERIFY(message(app));
}

void TestCommitWindow::keysFocusEachPart()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"Commit 1.txt"_s, "changed\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_VERIFY(diffEndsWith(app, u"+changed"_s));

    app.press(Qt::CTRL | Qt::Key_4);
    QVERIFY(hasFocusIn(message(app)));
    app.press(Qt::CTRL | Qt::Key_1);
    QVERIFY(hasFocusIn(app.find(unstagedList)));
    app.press(Qt::CTRL | Qt::Key_2);
    QVERIFY(hasFocusIn(app.find(u"diffText"_s)));
    app.press(Qt::CTRL | Qt::Key_3);
    QVERIFY(hasFocusIn(app.find(stagedList)));
}

void TestCommitWindow::stagesAndUnstagesSelectedFiles()
{
    const TestRepository repository;
    for (const QString &name : {u"a"_s, u"b"_s, u"c"_s}) {
        repository.write(name, "new\n");
    }
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=First"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 3);

    clickFile(app, unstagedList, u"a"_s);
    clickFile(app, unstagedList, u"c"_s, Qt::ControlModifier);
    app.press(Qt::Key_S);
    QTRY_COMPARE(staged(app), QStringList({u"a, added"_s, u"c, added"_s}));
    QCOMPARE(unstaged(app), QStringList{u"b, untracked"_s});
    QCOMPARE(status(repository), u"A  a\nA  c\n?? b"_s);

    clickFile(app, stagedList, u"c"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(unstaged(app), QStringList({u"b, untracked"_s, u"c, untracked"_s}));
    QCOMPARE(status(repository), u"A  a\n?? b\n?? c"_s);

    // The main window follows.
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: 2 untracked"_s, u"Commit index: 1 added"_s}));
}

void TestCommitWindow::stagesAndUnstagesEveryKindOfChange()
{
    TestRepository repository;
    repository.write(u"changed"_s, "old\n");
    repository.write(u"deleted"_s, "was here\n");
    repository.write(u"old name"_s, "some contents\n");
    repository.write(u"becomes folder"_s, "file\n");
    repository.commit(u"First"_s);
    repository.write(u"changed"_s, "new\n");
    QFile::remove(repository.path(u"deleted"_s));
    QFile::rename(repository.path(u"old name"_s), repository.path(u"new name"_s));
    QFile::remove(repository.path(u"becomes folder"_s));
    repository.write(u"becomes folder/file"_s, "in a folder\n");
    repository.write(u"-dash"_s, "dash\n");
    // Its name isn't valid UTF-8, has wildcards and spans two lines.
    repository.git({u"-c"_s, u"alias.make=!printf odd >\"$(printf 'odd *?[a] \\377\\nx')\""_s, u"make"_s});
    const QString before = status(repository);
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 8);

    app.press(Qt::CTRL | Qt::Key_S);
    QTRY_COMPARE(unstaged(app).size(), 0);
    QVERIFY(staged(app).contains(u"old name → new name, renamed"_s));
    QVERIFY(staged(app).contains(u"deleted, deleted"_s));
    QCOMPARE(repository.git({u"diff"_s, u"--name-only"_s}), QString());
    QCOMPARE(repository.git({u"ls-files"_s, u"--others"_s}), QString());

    QTest::mouseClick(app.find(u"unstageAll"_s), Qt::LeftButton);
    QTRY_COMPARE(unstaged(app).size(), 8);
    QCOMPARE(staged(app), QStringList());
    QCOMPARE(status(repository), before);
}

void TestCommitWindow::unstagesBeforeTheFirstCommit()
{
    const TestRepository repository = Fixtures::empty();
    repository.write(u"new"_s, "new\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app), QStringList{u"new, untracked"_s});

    app.press(Qt::CTRL | Qt::Key_S);
    QTRY_COMPARE(staged(app), QStringList{u"new, added"_s});
    QTRY_VERIFY(diffEndsWith(app, u"+new"_s));
    app.press(Qt::CTRL | Qt::Key_3);
    app.press(Qt::Key_U);
    QTRY_COMPARE(unstaged(app), QStringList{u"new, untracked"_s});
    QCOMPARE(status(repository), u"?? new"_s);
}

void TestCommitWindow::stageAllLeavesConflictsAndFilteredFiles()
{
    TestRepository repository;
    repository.write(u"both"_s, "base\n");
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s});
    repository.write(u"both"_s, "theirs\n");
    repository.commit(u"Theirs"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"both"_s, "ours\n");
    repository.commit(u"Ours"_s);
    repository.git({u"-c"_s, u"alias.try=!git merge --quiet other >/dev/null || true"_s, u"try"_s});
    repository.write(u"new one"_s, "1\n");
    repository.write(u"new two"_s, "2\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app), QStringList({u"both, conflicted"_s, u"new one, untracked"_s, u"new two, untracked"_s}));

    auto *filter = app.find(unstagedList)->findChild<QLineEdit *>(u"fileFilter"_s);
    filter->setText(u"o"_s);
    filter->setText(u"one"_s);
    app.press(Qt::CTRL | Qt::Key_S);
    QTRY_VERIFY(staged(app).contains(u"new one, added"_s));
    filter->clear();
    QCOMPARE(unstaged(app), QStringList({u"both, conflicted"_s, u"new two, untracked"_s}));
    app.press(Qt::CTRL | Qt::Key_S);
    QTRY_COMPARE(unstaged(app), QStringList{u"both, conflicted"_s});
    QVERIFY(!isEnabled(app, u"stageAll"_s));

    // Staging the file itself says that the conflict is resolved.
    repository.write(u"both"_s, "both\n");
    clickFile(app, unstagedList, u"both"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(unstaged(app), QStringList());
    QCOMPARE(repository.git({u"ls-files"_s, u"--unmerged"_s}), QString());
}

void TestCommitWindow::selectionMovesOnAfterStaging()
{
    const TestRepository repository = Fixtures::linear();
    for (const QString &name : {u"a"_s, u"b"_s, u"c"_s}) {
        repository.write(name, "new\n");
    }
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 3);

    clickFile(app, unstagedList, u"b"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(files(app, unstagedList, true), QStringList{u"c, untracked"_s});
    QTRY_COMPARE(labelText(app, u"diffTitle"_s), u"Unstaged: c"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(files(app, unstagedList, true), QStringList{u"a, untracked"_s});
}

void TestCommitWindow::lettersAreTypedInTheMessage()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"new"_s, "new\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 1);

    app.press(Qt::CTRL | Qt::Key_4);
    app.press(Qt::Key_S);
    app.press(Qt::Key_U);
    QCOMPARE(message(app)->toPlainText(), u"su"_s);
    QCOMPARE(status(repository), u"?? new"_s);
}

void TestCommitWindow::ignoresUntrackedFiles()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u".gitignore"_s, "*.o"); // Without a final newline.
    repository.git({u"add"_s, u".gitignore"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--message=Ignore"_s});
    repository.write(u"Commit 1.txt"_s, "changed\n");
    repository.write(u"folder/odd [a]* "_s, "1\n");
    repository.write(u"folder/odd a"_s, "2\n");
    repository.write(u"!#"_s, "3\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 4);

    clickFile(app, unstagedList, u"Commit 1.txt"_s, {}, Qt::RightButton);
    QVERIFY(app.disabledEntries(u"unstagedMenu"_s).contains(u"Add to .gitignore"_s));
    app.press(Qt::Key_Escape);

    clickFile(app, unstagedList, u"!#"_s);
    clickFile(app, unstagedList, u"folder/odd [a]* "_s, Qt::ControlModifier);
    clickFile(app, unstagedList, u"!#"_s, {}, Qt::RightButton);
    app.choose(u"unstagedMenu"_s, u"Add to .gitignore"_s);
    QTRY_COMPARE(unstaged(app), QStringList({u".gitignore, modified"_s, u"Commit 1.txt, modified"_s, u"folder/odd a, untracked"_s}));
    QCOMPARE(repository.git({u"check-ignore"_s, u"x.o"_s}), u"x.o"_s);
}

void TestCommitWindow::movesBetweenFiles()
{
    const TestRepository repository = Fixtures::linear();
    for (const QString &name : {u"a"_s, u"b"_s, u"c"_s}) {
        repository.write(name, name.toUtf8() + '\n');
    }
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_VERIFY(diffEndsWith(app, u"+a"_s));

    app.press(Qt::CTRL | Qt::Key_N);
    QTRY_VERIFY(diffEndsWith(app, u"+b"_s));
    // From elsewhere in the window too, where the focus stays.
    app.press(Qt::CTRL | Qt::Key_4);
    app.press(Qt::CTRL | Qt::Key_N);
    QTRY_VERIFY(diffEndsWith(app, u"+c"_s));
    app.press(Qt::CTRL | Qt::Key_N);
    QCOMPARE(files(app, unstagedList, true), QStringList{u"c, untracked"_s});
    app.press(Qt::CTRL | Qt::Key_P);
    QTRY_VERIFY(diffEndsWith(app, u"+b"_s));
    QVERIFY(hasFocusIn(message(app)));
}

void TestCommitWindow::refreshReadsFilesAgain()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"a"_s, "a\n");
    repository.write(u"b"_s, "b\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 2);
    app.press(Qt::CTRL | Qt::Key_A);
    QCOMPARE(files(app, unstagedList, true).size(), 2);

    repository.write(u"b"_s, "edited\n");
    repository.write(u"c"_s, "c\n");
    app.press(Qt::Key_F5);
    QTRY_COMPARE(unstaged(app).size(), 3);
    QCOMPARE(files(app, unstagedList, true), QStringList({u"a, untracked"_s, u"b, untracked"_s}));
    clickFile(app, unstagedList, u"b"_s);
    QTRY_VERIFY(diffEndsWith(app, u"+edited"_s));
}

void TestCommitWindow::commitsWhatIsStaged()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"in"_s, "in\n");
    repository.write(u"out"_s, "out\n");
    repository.git({u"add"_s, u"in"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(staged(app).size(), 1);

    // A line that starts with # is part of the message.
    typeMessage(app, u"Grüße\n\n#12 is fixed\n\n\n"_s);
    app.press(Qt::CTRL | Qt::Key_Return);

    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QCOMPARE(lastMessage(repository), u"Grüße\n\n#12 is fixed"_s);
    QCOMPARE(repository.git({u"show"_s, u"--name-only"_s, u"--format="_s}), u"in"_s);
    QCOMPARE(status(repository), u"?? out"_s);
    QTRY_COMPARE(app.subjects().value(0), u"Grüße"_s);
    QTRY_COMPARE(app.workingRows(), QStringList({u"Working directory: 1 untracked"_s, u"Commit index: no changes"_s}));
}

void TestCommitWindow::commitsFirstCommit()
{
    const TestRepository repository = Fixtures::empty();
    repository.write(u"new"_s, "new\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 1);

    app.press(Qt::CTRL | Qt::Key_S);
    QTRY_COMPARE(staged(app).size(), 1);
    typeMessage(app, u"First"_s);
    QTest::mouseClick(app.find(u"commit"_s), Qt::LeftButton);
    QTRY_COMPARE(app.subjects(), QStringList{u"First"_s});
}

void TestCommitWindow::needsStagedFilesAndMessage()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"new"_s, "new\n");
    const QString head = repository.id();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 1);

    typeMessage(app, u"Message"_s);
    QCOMPARE(labelText(app, u"commitHint"_s), u"Nothing is staged."_s);
    QVERIFY(!isEnabled(app, u"commit"_s));
    app.press(Qt::CTRL | Qt::Key_Return);
    QVERIFY(app.shows(u"commitWindow"_s));

    app.press(Qt::CTRL | Qt::Key_S);
    QTRY_VERIFY(isEnabled(app, u"commit"_s));
    typeMessage(app, u" \n "_s);
    QCOMPARE(labelText(app, u"commitHint"_s), u"Enter a commit message."_s);
    QVERIFY(!isEnabled(app, u"commit"_s));
    QCOMPARE(repository.id(), head);
}

void TestCommitWindow::concludesMergeWithoutChanges()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"side"_s, u"HEAD~1"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"side"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message=Side"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"merge"_s, u"--quiet"_s, u"--no-commit"_s, u"side"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);

    typeMessage(app, u"Merged"_s);
    QTRY_VERIFY(isEnabled(app, u"commit"_s));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_COMPARE(app.subjects().value(0), u"Merged"_s);
    QCOMPARE(repository.id(u"HEAD^2"_s), repository.id(u"side"_s));
}

void TestCommitWindow::failingHookKeepsMessageAndStaging()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"new"_s, "new\n");
    repository.git({u"add"_s, u"new"_s});
    repository.setHook(u"pre-commit"_s, "echo checking\necho the check failed >&2\nexit 1\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(staged(app).size(), 1);
    typeMessage(app, u"Message"_s);

    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(!failure(app).isEmpty());
    QVERIFY2(failure(app).contains(u"checking\nthe check failed"_s), qPrintable(failure(app)));
    // It belongs to the window that the commit was made in.
    QCOMPARE(app.find(u"failureDialog"_s)->parentWidget(), app.find(u"commitWindow"_s));
    app.press(Qt::Key_Escape);
    QTRY_VERIFY(failure(app).isEmpty());
    QCOMPARE(message(app)->toPlainText(), u"Message"_s);
    QCOMPARE(staged(app), QStringList{u"new, added"_s});
    QCOMPARE(status(repository), u"A  new"_s);

    repository.setHook(u"pre-commit"_s, "exit 0\n");
    app.find(u"commitWindow"_s)->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
    QTRY_VERIFY(isEnabled(app, u"commit"_s));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_COMPARE(app.subjects().value(0), u"Message"_s);
}

void TestCommitWindow::hooksAndSigningApply()
{
    const TestRepository repository = Fixtures::linear();
    repository.setHook(u"commit-msg"_s, "(echo; echo 'Checked-by: hook') >>\"$1\"\n");
    // Stands in for GnuPG: Git wants a signature, and a line saying that it was made.
    repository.setHook(u"sign"_s, "cat >/dev/null\necho '[GNUPG:] SIG_CREATED ' >&2\necho '-----BEGIN PGP SIGNATURE-----'\necho '-----END PGP SIGNATURE-----'\n");
    repository.git({u"config"_s, u"gpg.program"_s, repository.path(u".git/hooks/sign"_s)});
    repository.git({u"config"_s, u"commit.gpgSign"_s, u"true"_s});
    repository.write(u"new"_s, "new\n");
    repository.git({u"add"_s, u"new"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(staged(app).size(), 1);

    typeMessage(app, u"Signed"_s);
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_COMPARE(app.subjects().value(0), u"Signed"_s);
    const QString commit = repository.git({u"cat-file"_s, u"commit"_s, u"HEAD"_s});
    QVERIFY2(commit.contains(u"gpgsig -----BEGIN PGP SIGNATURE-----"_s), qPrintable(commit));
    QVERIFY2(commit.contains(u"Checked-by: hook"_s), qPrintable(commit));
}

void TestCommitWindow::templateFillsTheMessage()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u".git/template"_s, "Subject\n\n# Say why, not what.\nTicket: \n");
    repository.git({u"config"_s, u"commit.template"_s, u".git/template"_s});
    repository.write(u"new"_s, "new\n");
    repository.git({u"add"_s, u"new"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);

    QTRY_COMPARE(message(app)->toPlainText(), u"Subject\n\n# Say why, not what.\nTicket: \n"_s);
    QTRY_COMPARE(labelText(app, u"commitHint"_s), u"Edit the commit message. It is still the template."_s);
    QVERIFY(!isEnabled(app, u"commit"_s));

    typeMessage(app, u"Real subject\n\n# Say why, not what.\nTicket: 5\n"_s);
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_COMPARE(app.subjects().value(0), u"Real subject"_s);
    QCOMPARE(lastMessage(repository), u"Real subject\n\nTicket: 5"_s);
}

void TestCommitWindow::unreadableTemplateIsReported()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"config"_s, u"commit.template"_s, u"missing"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_VERIFY2(app.message().contains(u"template"_s) && app.message().contains(u"missing"_s), qPrintable(app.message()));
}

void TestCommitWindow::detachedHeadIsFlagged()
{
    const TestRepository repository = Fixtures::detachedHead();
    const QString id = repository.git({u"rev-parse"_s, u"--short"_s, u"HEAD"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_VERIFY(app.shows(u"detachedWarning"_s));
    QVERIFY(app.find(u"commitWindow"_s)->windowTitle().contains(u"detached HEAD at "_s + id));

    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    app.press(Qt::Key_F5);
    QTRY_VERIFY(!app.shows(u"detachedWarning"_s));
    QTRY_VERIFY(app.find(u"commitWindow"_s)->windowTitle().contains(u"main"_s));
}

void TestCommitWindow::bareRepositoryHasNoCommitWindow()
{
    const TestRepository source = Fixtures::linear();
    const QString path = newTemporaryDirectory() + u"/bare.git"_s;
    source.git({u"clone"_s, u"--quiet"_s, u"--bare"_s, u"."_s, path});
    AppDriver app({path});
    QTRY_COMPARE(app.subjects().size(), 3);
    QVERIFY(!app.menuItem(u"Commands"_s, u"Commit…"_s)->isEnabled());
}

void TestCommitWindow::shortcutsBelongToTheActiveWindow()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"new"_s, "new\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(unstaged(app).size(), 1);

    // Ctrl+3 is the Diff tab in the main window, and Ctrl+O belongs only to it.
    app.press(Qt::CTRL | Qt::Key_3);
    QVERIFY(!app.shows(u"diffPanel"_s));
    app.press(Qt::CTRL | Qt::Key_O);
    QVERIFY(!app.shows(u"openRepositoryDialog"_s));

    app.window()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.window()));
    app.press(Qt::CTRL | Qt::Key_3);
    QVERIFY(app.shows(u"diffPanel"_s));
    app.press(Qt::CTRL | Qt::Key_S);
    app.press(Qt::CTRL | Qt::Key_1);
    QVERIFY(hasFocusIn(app.find(u"revisionGrid"_s)));
    QCOMPARE(status(repository), u"?? new"_s);
}

void TestCommitWindow::viewerCommandsWorkInBothWindows()
{
    const TestRepository repository;
    repository.write(u"file"_s, "1\n2\n3\n4\n5\n6\n7\n8\n9\n");
    repository.git({u"add"_s, u"file"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"--message=First"_s});
    repository.write(u"file"_s, "1\n2\n3\n4\nfive\n6\n7\n8\n9\n");
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_VERIFY(diffEndsWith(app, u"+five\n 6\n 7\n 8"_s));

    app.press(Qt::CTRL | Qt::Key_2);
    app.press(Qt::CTRL | Qt::Key_Plus);
    QTRY_VERIFY(diffEndsWith(app, u"+five\n 6\n 7\n 8\n 9"_s));
    app.press(Qt::Key_X);
    // The other window follows the preference.
    const QAction *inMainWindow = app.window()->commands()->action(u"viewer.toggleSyntax"_s);
    QVERIFY(!inMainWindow->isChecked());

    app.window()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.window()));
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_COMPARE(app.find(u"diffText"_s)->window(), app.window());
    app.find(u"diffText"_s)->setFocus();
    app.press(Qt::Key_X);
    QVERIFY(inMainWindow->isChecked());
}

void TestCommitWindow::openingAgainShowsTheSameWindow()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    typeMessage(app, u"Unfinished"_s);

    app.window()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.window()));
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_COMPARE(QApplication::activeWindow(), app.find(u"commitWindow"_s));
    QCOMPARE(message(app)->toPlainText(), u"Unfinished"_s);

    app.press(Qt::CTRL | Qt::Key_W);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QVERIFY(app.shows(u"revisionGrid"_s));
}

void TestCommitWindow::closesWithTheRepository()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openCommitWindow(app);
    app.window()->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.window()));
    app.press(Qt::CTRL | Qt::Key_W);
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
}

void TestCommitWindow::closingWaitsForTheCommit()
{
    const TestRepository repository = Fixtures::linear();
    repository.write(u"new"_s, "new\n");
    repository.git({u"add"_s, u"new"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(staged(app).size(), 1);
    typeMessage(app, u"Slow"_s);
    repository.hold();

    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_VERIFY(repository.isHolding());
    QVERIFY(!isEnabled(app, u"unstage"_s));
    QVERIFY(!app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());
    app.press(Qt::CTRL | Qt::Key_W);
    QVERIFY(app.shows(u"commitWindow"_s));
    QVERIFY(app.message().contains(u"still"_s));

    repository.release();
    QTRY_VERIFY(!app.shows(u"commitWindow"_s));
    QTRY_COMPARE(app.subjects().value(0), u"Slow"_s);
}

void TestCommitWindow::closingWindowsEndsTheProgramOnlyWithTheMainOne()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    openCommitWindow(app);

    QTimer::singleShot(0, qApp, [&app] {
        app.find(u"commitWindow"_s)->close();
    });
    QCOMPARE(runFor(300), stillRunning);
    QVERIFY(app.shows(u"mainWindow"_s));

    openCommitWindow(app);
    QTimer::singleShot(0, app.window(), [&app] {
        app.window()->close();
    });
    QCOMPARE(runFor(5000), 0);
    QVERIFY(!app.shows(u"commitWindow"_s));
}

void TestCommitWindow::refusesIfHeadHasMoved()
{
    const TestRepository repository = Fixtures::linear();
    repository.git({u"branch"_s, u"other"_s});
    repository.write(u"new"_s, "new\n");
    repository.git({u"add"_s, u"new"_s});
    AppDriver app({repository.path()});
    openCommitWindow(app);
    QTRY_COMPARE(staged(app).size(), 1);
    typeMessage(app, u"Message"_s);

    const QString head = repository.id();
    repository.git({u"switch"_s, u"--quiet"_s, u"other"_s});
    app.press(Qt::CTRL | Qt::Key_Return);

    QTRY_VERIFY2(failure(app).contains(u"HEAD has changed"_s), qPrintable(failure(app)));
    QCOMPARE(repository.id(u"other"_s), head);
    QCOMPARE(status(repository), u"A  new"_s);
    app.press(Qt::Key_Escape);

    // The window now says where the commit goes, so the user can go on.
    QTRY_VERIFY(app.find(u"commitWindow"_s)->windowTitle().contains(u"Commit to other"_s));
    QCOMPARE(message(app)->toPlainText(), u"Message"_s);
    app.find(u"commitWindow"_s)->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
    QTRY_VERIFY(isEnabled(app, u"commit"_s));
    app.press(Qt::CTRL | Qt::Key_Return);
    QTRY_COMPARE(app.subjects().value(0), u"Message"_s);
    QCOMPARE(repository.id(u"main"_s), head);
}

APP_TEST_MAIN(TestCommitWindow)
#include "test_commitwindow.moc"
