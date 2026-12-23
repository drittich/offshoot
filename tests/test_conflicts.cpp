#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>

using namespace Qt::StringLiterals;

class TestConflicts : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void listsEachKind();
    void namesTheSides_data();
    void namesTheSides();
    void usesOneSide_data();
    void usesOneSide();
    void usesYourOwnCommitInRebase();
    void useCanBeCancelled_data();
    void useCanBeCancelled();
    void useStopsIfConflictsChanged();
    void resolvesSeveralFilesAtOnce();
    void resolvesUnusualNames_data();
    void resolvesUnusualNames();
    void resolvesSubmodule_data();
    void resolvesSubmodule();
    void mergeToolResolves();
    void mergeToolThatGivesUp();
    void mergeToolIsMissing();
    void markingWarnsAboutMarkers();
    void markingWarnsAfterRenames();
    void commitWindowWarnsAboutMarkers();
    void continueCompletesMerge();
    void showsNextCommitOfRebase();
    void checkoutWaitsForSeries();
};

namespace
{
/// Runs git where it is expected to stop, as the user might in a terminal.
void gitThatStops(const TestRepository &repository, const QStringList &arguments)
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"GIT_EDITOR"_s, u"true"_s);
    process.setProcessEnvironment(environment);
    process.setWorkingDirectory(repository.path());
    process.start(u"git"_s, arguments);
    QVERIFY(process.waitForFinished());
    QVERIFY2(process.exitCode() != 0, "Git was expected to stop");
}

QByteArray contents(const TestRepository &repository, const QString &file)
{
    QFile opened(repository.path(file));
    return opened.open(QIODevice::ReadOnly) ? opened.readAll() : QByteArray("(no file)");
}

QString unmerged(const TestRepository &repository)
{
    return repository.git({u"ls-files"_s, u"--unmerged"_s});
}

/// The index and the files.
QString state(const TestRepository &repository)
{
    return repository.git({u"ls-files"_s, u"--stage"_s}) + u'\n' + repository.git({u"status"_s, u"--porcelain=v2"_s});
}

/// Main and topic, with a conflict of each common kind when topic is merged into main.
TestRepository manyConflicts()
{
    TestRepository repository;
    for (const char *file : {"both", "gone here", "gone there"}) {
        repository.write(QString::fromLatin1(file), "base\n");
    }
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    for (const char *file : {"both", "gone here", "added"}) {
        repository.write(QString::fromLatin1(file), "topic\n");
    }
    QFile::remove(repository.path(u"gone there"_s));
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    for (const char *file : {"both", "gone there", "added"}) {
        repository.write(QString::fromLatin1(file), "main\n");
    }
    QFile::remove(repository.path(u"gone here"_s));
    repository.commit(u"Main work"_s);
    return repository;
}

QTreeWidget *files(const AppDriver &app)
{
    return app.find<QTreeWidget>(u"conflictedFiles"_s);
}

/// Each file in conflict as "path: kind".
QStringList conflicts(const AppDriver &app)
{
    const QTreeWidget *list = files(app);
    QStringList rows;
    for (int row = 0; list && row < list->topLevelItemCount(); ++row) {
        rows << list->topLevelItem(row)->text(0) + u": "_s + list->topLevelItem(row)->text(1);
    }
    return rows;
}

/// Waits for the notice about conflicts and presses its button.
void openConflicts(const AppDriver &app)
{
    const auto button = [&app]() -> QToolButton * {
        const auto *notice = app.find<KMessageWidget>(u"operationNotice"_s);
        const QList<QToolButton *> buttons = notice ? notice->findChildren<QToolButton *>() : QList<QToolButton *>();
        for (QToolButton *button : buttons) {
            if (button->isVisible() && KLocalizedString::removeAcceleratorMarker(button->text()) == u"Resolve Conflicts…"_s) {
                return button;
            }
        }
        return nullptr;
    };
    QTRY_VERIFY(button());
    button()->click();
    QTRY_VERIFY(files(app));
}

void selectFile(const AppDriver &app, const QString &path)
{
    const QList<QTreeWidgetItem *> items = files(app)->findItems(path, Qt::MatchExactly);
    QCOMPARE(items.size(), 1);
    files(app)->setCurrentItem(items.first());
}

QString sides(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"conflictSides"_s);
    return label ? label->text() : QString();
}

QString hint(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"conflictHint"_s);
    return label ? label->text() : QString();
}

QString buttonText(const AppDriver &app, const QString &name)
{
    const auto *button = app.find<QToolButton>(name);
    return button ? button->text() : u"no button"_s;
}

bool isEnabled(const AppDriver &app, const QString &name)
{
    const auto *button = app.find<QToolButton>(name);
    return button && button->isEnabled();
}

void press(const AppDriver &app, const QString &button)
{
    QTRY_VERIFY2(isEnabled(app, button), qPrintable(button));
    app.find<QToolButton>(button)->click();
}

QString confirmation(const AppDriver &app)
{
    const auto *box = app.find<QMessageBox>(u"confirmation"_s);
    return box ? box->text() + u'\n' + box->informativeText() : QString();
}

void confirm(const AppDriver &app)
{
    QTRY_VERIFY(!confirmation(app).isEmpty());
    app.find<QPushButton>(u"confirmButton"_s)->click();
}

QString failure(const AppDriver &app)
{
    const auto *message = app.find<QLabel>(u"failureMessage"_s);
    const auto *output = app.find<QPlainTextEdit>(u"failureOutput"_s);
    return message && output ? message->text() + u'\n' + output->toPlainText() : QString();
}

/// Configures a merge tool that is a shell script. It gets the versions as $BASE, $LOCAL and $REMOTE, and writes $MERGED.
void setMergeTool(const TestRepository &repository, const QString &script)
{
    repository.git({u"config"_s, u"merge.tool"_s, u"stub"_s});
    repository.git({u"config"_s, u"mergetool.stub.cmd"_s, script});
    repository.git({u"config"_s, u"mergetool.stub.trustExitCode"_s, u"true"_s});
    repository.git({u"config"_s, u"mergetool.keepBackup"_s, u"false"_s});
}
}

void TestConflicts::listsEachKind()
{
    const TestRepository repository = manyConflicts();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);

    QCOMPARE(conflicts(app),
             QStringList({u"added: Added on both sides"_s,
                          u"both: Changed on both sides"_s,
                          u"gone here: Changed in “topic”, deleted in “main”"_s,
                          u"gone there: Changed in “main”, deleted in “topic”"_s}));
    QCOMPARE(sides(app), u"“main”: the current branch\n“topic”: what is being merged"_s);
    QCOMPARE(buttonText(app, u"useOurs"_s), u"Use “main”"_s);
    QCOMPARE(buttonText(app, u"useTheirs"_s), u"Use “topic”"_s);

    selectFile(app, u"both"_s);
    QVERIFY(isEnabled(app, u"mergeTool"_s));
    selectFile(app, u"gone here"_s);
    QVERIFY(!isEnabled(app, u"mergeTool"_s));
    QVERIFY(!hint(app).isEmpty());
}

void TestConflicts::namesTheSides_data()
{
    QTest::addColumn<QStringList>("command");
    QTest::addColumn<QString>("branch");
    QTest::addColumn<QString>("ours");
    QTest::addColumn<QString>("theirs");
    // "<id>" stands for the short id of the topic's commit.
    const QString ontoMain = u"“main”: what you are rebasing “topic” onto"_s;
    const QString ownCommit = u"<id> “Topic work”: your commit from “topic”"_s;
    QTest::newRow("rebase") << QStringList{u"rebase"_s, u"main"_s} << u"topic"_s << ontoMain << ownCommit;
    QTest::newRow("rebase --apply") << QStringList{u"rebase"_s, u"--apply"_s, u"main"_s} << u"topic"_s << ontoMain << ownCommit;
    QTest::newRow("cherry-pick") << QStringList{u"cherry-pick"_s, u"topic"_s} << u"main"_s << u"“main”: the current branch"_s
                                 << u"<id> “Topic work”: the commit being cherry-picked"_s;
    QTest::newRow("revert") << QStringList{u"revert"_s, u"topic"_s} << u"main"_s << u"“main”: the current branch"_s << u"before <id> “Topic work”: "_s;
    QTest::newRow("squash") << QStringList{u"merge"_s, u"--squash"_s, u"topic"_s} << u"main"_s << u"“main”: the current branch"_s
                            << u"“topic”: what is being merged"_s;
    QTest::newRow("detached") << QStringList{u"merge"_s, u"topic"_s} << u"main~0"_s << u": the commit that is checked out"_s
                              << u"“topic”: what is being merged"_s;
    QTest::newRow("stash") << QStringList{u"stash"_s, u"pop"_s, u"stash@{1}"_s} << u"main"_s << u"“main”: the current branch"_s
                           << u"stash “On topic: Wanted”: the stashed changes"_s;
    QTest::newRow("patches") << QStringList{u"am"_s, u"--3way"_s, u".git/topic.patch"_s} << u"main"_s << u"“main”: the current branch"_s
                             << u"the patch: "_s;
}

void TestConflicts::namesTheSides()
{
    QFETCH(const QStringList, command);
    QFETCH(const QString, branch);
    QFETCH(const QString, ours);
    QFETCH(QString, theirs);
    const TestRepository repository = Fixtures::conflicting();
    repository.git({u"format-patch"_s, u"--quiet"_s, u"-1"_s, u"--output=.git/topic.patch"_s, u"topic"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    for (const char *stash : {"Wanted", "Another"}) {
        repository.write(u"shared.txt"_s, stash);
        repository.git({u"stash"_s, u"push"_s, u"--quiet"_s, u"-m"_s, QString::fromLatin1(stash)});
    }
    repository.git({u"checkout"_s, u"--quiet"_s, branch});
    gitThatStops(repository, command);
    AppDriver app({repository.path()});
    openConflicts(app);

    theirs.replace(u"<id>"_s, repository.git({u"rev-parse"_s, u"--short"_s, u"topic"_s}));
    const QStringList lines = sides(app).split(u'\n');
    QCOMPARE(lines.size(), 2);
    QVERIFY2(lines[0].contains(ours), qPrintable(lines[0]));
    QVERIFY2(lines[1].startsWith(theirs), qPrintable(lines[1]));
}

void TestConflicts::usesOneSide_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("button");
    QTest::addColumn<QByteArray>("result");
    QTest::addColumn<QString>("staged");
    const QString ours = u"useOurs"_s;
    const QString theirs = u"useTheirs"_s;
    QTest::newRow("both, current branch") << u"both"_s << ours << QByteArray("main\n") << QString();
    QTest::newRow("both, merged branch") << u"both"_s << theirs << QByteArray("topic\n") << u"M\tboth"_s;
    QTest::newRow("added, merged branch") << u"added"_s << theirs << QByteArray("topic\n") << u"M\tadded"_s;
    QTest::newRow("deleted here, current branch") << u"gone here"_s << ours << QByteArray("(no file)") << QString();
    QTest::newRow("deleted here, merged branch") << u"gone here"_s << theirs << QByteArray("topic\n") << u"A\tgone here"_s;
    QTest::newRow("deleted there, current branch") << u"gone there"_s << ours << QByteArray("main\n") << QString();
    QTest::newRow("deleted there, merged branch") << u"gone there"_s << theirs << QByteArray("(no file)") << u"D\tgone there"_s;
}

void TestConflicts::usesOneSide()
{
    QFETCH(const QString, file);
    QFETCH(const QString, button);
    QFETCH(const QByteArray, result);
    QFETCH(const QString, staged);
    const TestRepository repository = manyConflicts();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);

    selectFile(app, file);
    press(app, button);
    QTRY_VERIFY(!confirmation(app).isEmpty());
    const QString text = confirmation(app);
    QVERIFY2(text.contains(u"• "_s + file), qPrintable(text));
    QVERIFY2(text.contains(button == u"useOurs"_s ? u"Use “main”"_s : u"Use “topic”"_s), qPrintable(text));
    QCOMPARE(text.contains(u"will be deleted"_s), result == "(no file)");
    confirm(app);

    QTRY_COMPARE(conflicts(app).size(), 3);
    QCOMPARE(contents(repository, file), result);
    QCOMPARE(repository.git({u"diff"_s, u"--cached"_s, u"--name-status"_s, u"--diff-filter=u"_s, u"--"_s, file}), staged);
    QVERIFY(!unmerged(repository).contains(u'\t' + file));
    QCOMPARE(repository.git({u"diff"_s, u"--name-only"_s, u"--"_s, file}), QString());
}

void TestConflicts::usesYourOwnCommitInRebase()
{
    const TestRepository repository = Fixtures::conflicting();
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    AppDriver app({repository.path()});
    openConflicts(app);

    QVERIFY2(buttonText(app, u"useTheirs"_s).contains(u"“Topic work”"_s), qPrintable(buttonText(app, u"useTheirs"_s)));
    press(app, u"useTheirs"_s);
    confirm(app);

    QTRY_COMPARE(unmerged(repository), QString());
    QCOMPARE(contents(repository, u"shared.txt"_s), "topic\n");
    QTRY_VERIFY(hint(app).contains(u"All conflicts are resolved"_s));
}

void TestConflicts::useCanBeCancelled_data()
{
    QTest::addColumn<int>("key");
    QTest::newRow("Enter") << int(Qt::Key_Return);
    QTest::newRow("Escape") << int(Qt::Key_Escape);
}

void TestConflicts::useCanBeCancelled()
{
    QFETCH(const int, key);
    const TestRepository repository = Fixtures::conflicting();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    repository.write(u"shared.txt"_s, "edited\n");
    const QString before = state(repository);
    AppDriver app({repository.path()});
    openConflicts(app);

    press(app, u"useTheirs"_s);
    QTRY_VERIFY(confirmation(app).contains(u"any edits of yours"_s));
    app.press(Qt::Key(key));

    QTRY_COMPARE(confirmation(app), QString());
    QVERIFY(isEnabled(app, u"useTheirs"_s));
    QCOMPARE(state(repository), before);
    QCOMPARE(contents(repository, u"shared.txt"_s), "edited\n");
}

void TestConflicts::useStopsIfConflictsChanged()
{
    const TestRepository repository = Fixtures::conflicting();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);
    press(app, u"useTheirs"_s);
    QTRY_VERIFY(!confirmation(app).isEmpty());

    // Meanwhile, the user resolves it in a terminal.
    repository.write(u"shared.txt"_s, "resolved\n");
    repository.git({u"add"_s, u"shared.txt"_s});
    confirm(app);

    QTRY_VERIFY2(failure(app).contains(u"have changed since"_s), qPrintable(failure(app)));
    QCOMPARE(contents(repository, u"shared.txt"_s), "resolved\n");
}

void TestConflicts::resolvesSeveralFilesAtOnce()
{
    const TestRepository repository = manyConflicts();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);

    files(app)->selectAll();
    QVERIFY(!isEnabled(app, u"mergeTool"_s));
    press(app, u"useTheirs"_s);
    confirm(app);

    QTRY_COMPARE(unmerged(repository), QString());
    QCOMPARE(repository.git({u"diff"_s, u"topic"_s, u"--"_s, u"both"_s, u"added"_s, u"gone here"_s, u"gone there"_s}), QString());
    QTRY_COMPARE(conflicts(app), QStringList());
}

void TestConflicts::resolvesUnusualNames_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("spaces") << u" two words "_s;
    QTest::newRow("pathspec") << u":(top)*"_s;
    QTest::newRow("option") << u"--force"_s;
    QTest::newRow("newline") << u"two\nlines"_s;
    QTest::newRow("quotes") << u"“ä”\"\\"_s;
}

void TestConflicts::resolvesUnusualNames()
{
    QFETCH(const QString, name);
    TestRepository repository;
    const auto change = [&](const QByteArray &text) {
        repository.write(name, text);
        repository.write(name + u" 2"_s, text);
        repository.write(u"other"_s, text);
    };
    change("base\n");
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    change("topic\n");
    QFile::remove(repository.path(name + u" 2"_s));
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    change("main\n");
    repository.commit(u"Main work"_s);
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);
    QCOMPARE(conflicts(app).size(), 3);

    // The warning finds the right file.
    for (QTreeWidgetItem *item : files(app)->findItems(u"other"_s, Qt::MatchExactly)) {
        files(app)->selectAll();
        item->setSelected(false);
    }
    press(app, u"markResolved"_s);
    QTRY_VERIFY(!confirmation(app).isEmpty());
    QCOMPARE(confirmation(app).count(u"• "_s), 1);
    app.press(Qt::Key_Escape);
    QTRY_COMPARE(confirmation(app), QString());

    press(app, u"useTheirs"_s);
    confirm(app);
    QTRY_COMPARE(conflicts(app), QStringList{u"other: Changed on both sides"_s});
    QCOMPARE(contents(repository, name), "topic\n");
    QVERIFY(!QFile::exists(repository.path(name + u" 2"_s)));
}

void TestConflicts::resolvesSubmodule_data()
{
    QTest::addColumn<QString>("button");
    QTest::addColumn<QString>("entry");
    QTest::newRow("changed there") << u"useTheirs"_s << u"160000 %1 0\tmodule"_s.arg(QString(40, u'3'));
    QTest::newRow("deleted here") << u"useOurs"_s << QString();
}

void TestConflicts::resolvesSubmodule()
{
    QFETCH(const QString, button);
    QFETCH(const QString, entry);
    TestRepository repository;
    const auto setModule = [&repository](QChar digit) {
        repository.git({u"update-index"_s, u"--add"_s, u"--cacheinfo"_s, u"160000,%1,module"_s.arg(QString(40, digit))});
        repository.git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"Module %1"_s.arg(digit)});
    };
    setModule(u'1');
    repository.git({u"branch"_s, u"topic"_s});
    repository.git({u"update-index"_s, u"--force-remove"_s, u"module"_s});
    repository.git({u"commit"_s, u"--quiet"_s, u"-m"_s, u"No module"_s});
    repository.git({u"symbolic-ref"_s, u"HEAD"_s, u"refs/heads/topic"_s});
    setModule(u'3');
    repository.git({u"symbolic-ref"_s, u"HEAD"_s, u"refs/heads/main"_s});
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s});
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);
    QCOMPARE(conflicts(app), QStringList{u"module: Changed in “topic”, deleted in “main” (submodule)"_s});
    QVERIFY(!isEnabled(app, u"mergeTool"_s));

    press(app, button);
    confirm(app);

    QTRY_COMPARE(repository.git({u"ls-files"_s, u"--stage"_s}), entry);
}

void TestConflicts::mergeToolResolves()
{
    const TestRepository repository = Fixtures::conflicting();
    // It waits, so that the test can see what the window says meanwhile.
    setMergeTool(repository, u"while [ ! -e .git/close-tool ]; do sleep 0.05; done; cat \"$LOCAL\" \"$REMOTE\" >\"$MERGED\""_s);
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);

    press(app, u"mergeTool"_s);
    QTRY_VERIFY2(app.message().contains(u"open in the merge tool stub"_s), qPrintable(app.message()));
    QVERIFY(!isEnabled(app, u"useOurs"_s));
    repository.write(u".git/close-tool"_s, {});

    QTRY_VERIFY(hint(app).contains(u"All conflicts are resolved"_s));
    QCOMPARE(app.message(), QString());
    QCOMPARE(contents(repository, u"shared.txt"_s), "main\ntopic\n");
    QCOMPARE(unmerged(repository), QString());
}

void TestConflicts::mergeToolThatGivesUp()
{
    const TestRepository repository = Fixtures::conflicting();
    setMergeTool(repository, u"echo cannot merge this; exit 1"_s);
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    const QString before = unmerged(repository);
    AppDriver app({repository.path()});
    openConflicts(app);

    press(app, u"mergeTool"_s);

    QTRY_VERIFY2(app.message().contains(u"still in conflict"_s) && app.message().contains(u"cannot merge this"_s), qPrintable(app.message()));
    QCOMPARE(unmerged(repository), before);
    QTRY_VERIFY(isEnabled(app, u"mergeTool"_s));
}

void TestConflicts::mergeToolIsMissing()
{
    const TestRepository repository = Fixtures::conflicting();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);

    press(app, u"mergeTool"_s);

    QTRY_VERIFY2(app.message().contains(u"git config --global merge.tool"_s), qPrintable(app.message()));
    QTRY_VERIFY(isEnabled(app, u"mergeTool"_s));
}

void TestConflicts::markingWarnsAboutMarkers()
{
    const TestRepository repository = Fixtures::conflicting();
    repository.write(u".git/info/attributes"_s, "shared.txt conflict-marker-size=12 whitespace=trailing-space\n");
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    const QByteArray unresolved = contents(repository, u"shared.txt"_s);
    QVERIFY(unresolved.contains("<<<<<<<<<<<<"));
    AppDriver app({repository.path()});
    openConflicts(app);

    press(app, u"markResolved"_s);
    QTRY_VERIFY2(confirmation(app).contains(u"• shared.txt"_s), qPrintable(confirmation(app)));
    app.press(Qt::Key_Return);
    QTRY_COMPARE(confirmation(app), QString());
    QVERIFY(!unmerged(repository).isEmpty());

    // Trailing spaces are nothing to warn about.
    repository.write(u"shared.txt"_s, "both  \n");
    press(app, u"markResolved"_s);
    QTRY_VERIFY(hint(app).contains(u"All conflicts are resolved"_s));
    QCOMPARE(confirmation(app), QString());
    QCOMPARE(repository.git({u"show"_s, u":shared.txt"_s}), u"both  "_s);

    // The user can insist.
    repository.git({u"checkout"_s, u"--quiet"_s, u"--merge"_s, u"--"_s, u"shared.txt"_s});
    app.press(Qt::Key_F5);
    QTRY_COMPARE(conflicts(app).size(), 1);
    press(app, u"markResolved"_s);
    confirm(app);
    QTRY_COMPARE(unmerged(repository), QString());
    QVERIFY(contents(repository, u"shared.txt"_s).contains("<<<<<<<"));
}

void TestConflicts::markingWarnsAfterRenames()
{
    TestRepository repository;
    const QByteArray common = "1\n2\n3\n4\n5\n6\n7\n8\n";
    repository.write(u"file"_s, common + "base\n");
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s});
    repository.git({u"mv"_s, u"file"_s, u"there"_s});
    repository.write(u"there"_s, common + "topic\n");
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"mv"_s, u"file"_s, u"here"_s});
    repository.write(u"here"_s, common + "main\n");
    repository.commit(u"Main work"_s);
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    QVERIFY(contents(repository, u"there"_s).contains("<<<<<<<"));
    AppDriver app({repository.path()});
    openConflicts(app);
    QCOMPARE(conflicts(app),
             QStringList({u"file: Deleted or renamed on both sides"_s,
                          u"here: Added or renamed only in “main”"_s,
                          u"there: Added or renamed only in “topic”"_s}));

    // What Git left there is the version of neither side.
    selectFile(app, u"here"_s);
    QVERIFY(!isEnabled(app, u"useOurs"_s));
    QVERIFY(isEnabled(app, u"useTheirs"_s));
    QVERIFY2(hint(app).contains(u"Both sides renamed"_s), qPrintable(hint(app)));

    files(app)->selectAll();
    press(app, u"markResolved"_s);

    QTRY_VERIFY2(confirmation(app).contains(u"• here\n• there"_s), qPrintable(confirmation(app)));
}

void TestConflicts::commitWindowWarnsAboutMarkers()
{
    const TestRepository repository = Fixtures::conflicting();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(isEnabled(app, u"stage"_s));

    press(app, u"stage"_s);
    QTRY_VERIFY2(confirmation(app).contains(u"• shared.txt"_s), qPrintable(confirmation(app)));
    app.press(Qt::Key_Escape);
    QTRY_COMPARE(confirmation(app), QString());
    QVERIFY(!unmerged(repository).isEmpty());

    repository.write(u"shared.txt"_s, "both\n");
    press(app, u"stage"_s);
    QTRY_COMPARE(unmerged(repository), QString());
}

void TestConflicts::continueCompletesMerge()
{
    const TestRepository repository = manyConflicts();
    const QString main = repository.id();
    gitThatStops(repository, {u"merge"_s, u"topic"_s});
    AppDriver app({repository.path()});
    openConflicts(app);
    QVERIFY(!isEnabled(app, u"continueOperation"_s));

    selectFile(app, u"added"_s);
    press(app, u"useOurs"_s);
    confirm(app);
    QTRY_COMPARE(conflicts(app).size(), 3);
    // The next file is selected.
    QCOMPARE(files(app)->currentItem()->text(0), u"both"_s);
    QVERIFY(!isEnabled(app, u"continueOperation"_s));
    files(app)->selectAll();
    press(app, u"useTheirs"_s);
    confirm(app);
    QTRY_VERIFY(hint(app).contains(u"All conflicts are resolved"_s));
    press(app, u"continueOperation"_s);

    QTRY_VERIFY(!app.shows(u"conflictWindow"_s));
    QCOMPARE(repository.git({u"log"_s, u"-1"_s, u"--format=%P"_s}), main + u' ' + repository.id(u"topic"_s));
    QCOMPARE(repository.git({u"status"_s, u"--porcelain"_s}), QString());
    QCOMPARE(repository.git({u"show"_s, u"HEAD:added"_s}), u"main"_s);
    QCOMPARE(repository.git({u"show"_s, u"HEAD:both"_s}), u"topic"_s);
}

void TestConflicts::showsNextCommitOfRebase()
{
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"switch"_s, u"--quiet"_s, u"topic"_s});
    repository.write(u"shared.txt"_s, "more\n");
    repository.commit(u"More work"_s);
    gitThatStops(repository, {u"rebase"_s, u"main"_s});
    AppDriver app({repository.path()});
    openConflicts(app);
    QVERIFY(sides(app).contains(u"“Topic work”"_s));

    // Go on in a terminal. The same file is then in conflict for the next commit.
    repository.write(u"shared.txt"_s, "both\n");
    repository.git({u"add"_s, u"shared.txt"_s});
    gitThatStops(repository, {u"rebase"_s, u"--continue"_s});
    app.press(Qt::Key_F5);

    QTRY_VERIFY2(sides(app).contains(u"“More work”"_s), qPrintable(sides(app)));
    QVERIFY(sides(app).contains(u"“main”: what you are rebasing “topic” onto"_s));
    QCOMPARE(conflicts(app).size(), 1);
}

void TestConflicts::checkoutWaitsForSeries()
{
    TestRepository repository = Fixtures::conflicting();
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"extra"_s, u"topic"_s});
    repository.commit(u"Extra work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    gitThatStops(repository, {u"cherry-pick"_s, u"topic"_s, u"extra"_s});
    // This leaves a commit still to be picked, but no conflict and no CHERRY_PICK_HEAD.
    repository.write(u"shared.txt"_s, "both\n");
    repository.commit(u"By hand"_s);
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());

    QTRY_VERIFY(app.find<QAbstractItemView>(u"refsTree"_s)->model()->rowCount() > 0);
    app.doubleClickRef(u"topic"_s);

    QTRY_VERIFY2(failure(app).contains(u"unfinished"_s), qPrintable(failure(app)));
    QCOMPARE(repository.git({u"branch"_s, u"--show-current"_s}), u"main"_s);
}

APP_TEST_MAIN(TestConflicts)
#include "test_conflicts.moc"
