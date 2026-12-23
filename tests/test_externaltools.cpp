#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KConfig>
#include <KConfigGroup>
#include <KMessageWidget>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTreeView>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

using namespace Qt::StringLiterals;

namespace
{
void writeFile(const QString &path, const QByteArray &contents)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void writeProgram(const QString &path, const QByteArray &script)
{
    writeFile(path, "#!/bin/sh\n" + script);
    QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
}

/// A stand-in for a program that the app starts. It notes what it was given.
class Stub
{
public:
    /// @p script runs after the stub has made its note.
    explicit Stub(const QByteArray &script = {})
        : m_directory(newTemporaryDirectory())
    {
        const QByteArray note = QFile::encodeName(m_directory) + "/note";
        // The note appears all at once. The contents of files are noted too, because git removes its temporary ones.
        writeProgram(program(),
                     "{ pwd; for f in \"$@\"; do echo \"$f\"; done; } > " + note + ".args\n" //
                         + "for f in \"$@\"; do [ -f \"$f\" ] && cat \"$f\"; done > " + note + ".contents\n" //
                         + "mv " + note + ".contents " + note + "-contents; mv " + note + ".args " + note + '\n' + script);
    }

    QString program() const
    {
        return m_directory + u"/stub"_s;
    }
    QString path(const QString &name) const
    {
        return m_directory + u'/' + name;
    }
    bool wasStarted() const
    {
        return QFile::exists(path(u"note"_s));
    }
    /// The folder it was started in.
    QString folder() const
    {
        return lines().value(0);
    }
    QStringList arguments() const
    {
        return lines().mid(1);
    }
    /// The contents of the files it was given, one after another.
    QByteArray contents() const
    {
        return readFile(path(u"note-contents"_s));
    }
    void forget() const
    {
        QFile::remove(path(u"note"_s));
    }

private:
    QStringList lines() const
    {
        return QString::fromUtf8(readFile(path(u"note"_s))).trimmed().split(u'\n');
    }

    QString m_directory;
};

/// Makes a stub the difftool of a repository.
void useDifftool(const TestRepository &repository, const Stub &stub)
{
    repository.git({u"config"_s, u"diff.tool"_s, u"stub"_s});
    repository.git({u"config"_s, u"difftool.stub.cmd"_s, u"'%1' \"$LOCAL\" \"$REMOTE\""_s.arg(stub.program())});
}

/// Installs a stub as the default application for some types of file. The desktop finds it as it would a real one.
void useApplication(const QString &name, const QString &program, const QStringList &types)
{
    writeFile(qEnvironmentVariable("XDG_DATA_HOME") + u"/applications/"_s + name + u".desktop"_s,
              u"[Desktop Entry]\nType=Application\nName=%1\nExec=%2 %f\nMimeType=%3;\n"_s.arg(name, program, types.join(u';')).toUtf8());
    KConfig associations(qEnvironmentVariable("XDG_CONFIG_HOME") + u"/mimeapps.list"_s, KConfig::SimpleConfig);
    for (const QString &type : types) {
        associations.group(u"Default Applications"_s).writeEntry(type, QString(name + u".desktop"_s));
    }
}

/// The folder that programs are looked for in first.
QString programs()
{
    static const QString directory = newTemporaryDirectory();
    return directory;
}

/// Puts a program in place of the real one with this name.
void install(const QString &name, const QString &program)
{
    QFile::remove(programs() + u'/' + name);
    QVERIFY(QFile::link(program, programs() + u'/' + name));
}

void useTerminal(const QString &program)
{
    KConfig settings(qEnvironmentVariable("XDG_CONFIG_HOME") + u"/kdeglobals"_s, KConfig::SimpleConfig);
    settings.group(u"General"_s).writeEntry("TerminalApplication", program);
}

QStringList files(const AppDriver &app, const QString &listName = u"fileList"_s)
{
    QStringList names;
    if (const QWidget *widget = app.find(listName)) {
        const auto *list = qobject_cast<const QTreeWidget *>(widget);
        list = list ? list : widget->findChild<QTreeWidget *>();
        for (QTreeWidgetItemIterator it(const_cast<QTreeWidget *>(list), QTreeWidgetItemIterator::NotHidden); *it; ++it) {
            if ((*it)->parent()) {
                names << (*it)->data(0, Qt::AccessibleTextRole).toString();
            }
        }
    }
    return names;
}

/// Goes to a file of the Diff tab's list.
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

/// Goes to the Diff tab of the selected row.
void openDiff(const AppDriver &app)
{
    QTRY_VERIFY(!app.selectedSubjects().isEmpty() || !app.selectedWorkingRows().isEmpty());
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(!files(app).isEmpty());
}

/// Goes to the File tree tab of the selected commit and selects a file in the root folder.
void openInTree(const AppDriver &app, const QString &name)
{
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.press(Qt::CTRL | Qt::Key_4);
    QTRY_VERIFY(app.find<QTreeView>(u"fileTree"_s));
    auto *tree = app.find<QTreeView>(u"fileTree"_s);
    QTRY_VERIFY(tree->model()->rowCount() > 0);
    for (int row = 0; row < tree->model()->rowCount(); ++row) {
        const QModelIndex index = tree->model()->index(row, 0);
        if (index.data().toString() == name) {
            QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualRect(index).center());
            return;
        }
    }
    QFAIL(qPrintable(u"The tree has no file "_s + name));
}

/// Opens the context menu of the selected file and returns the entries that can be chosen, then closes it.
QStringList offered(const AppDriver &app, const QString &view, const QString &menu)
{
    auto *widget = app.find<QAbstractItemView>(view);
    if (!widget) {
        return {};
    }
    const QPoint position = widget->visualRect(widget->currentIndex()).center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, widget->viewport()->mapToGlobal(position));
    QApplication::sendEvent(widget->viewport(), &event);
    const QStringList entries = app.enabledEntries(menu);
    while (QWidget *popup = QApplication::activePopupWidget()) {
        popup->close();
    }
    return entries;
}

bool offers(const AppDriver &app, const QString &entry)
{
    return offered(app, u"fileList"_s, u"changedFileMenu"_s).contains(entry);
}

QString shownText(const AppDriver &app)
{
    const auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    return view ? view->toPlainText() : QString();
}

/// "First" and "Second", which change only the line of "story" from "one" to "two".
TestRepository story()
{
    TestRepository repository;
    const auto commit = [&repository](const QByteArray &line, const QString &subject) {
        repository.write(u"story"_s, line);
        repository.git({u"add"_s, u"story"_s});
        repository.git({u"commit"_s, u"--quiet"_s, u"--message"_s, subject});
    };
    commit("one\n", u"First"_s);
    commit("two\n", u"Second"_s);
    return repository;
}

/// Notes what the banner says each time it appears.
class MessageRecorder : public QObject
{
public:
    explicit MessageRecorder(KMessageWidget *banner)
    {
        banner->installEventFilter(this);
    }

    QStringList messages;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show) {
            messages << static_cast<KMessageWidget *>(watched)->text();
        }
        return false;
    }
};

const QString editEntry = u"Edit File"_s;
const QString temporaryEntry = u"Open as Temporary File"_s;
const QString saveEntry = u"Save As…"_s;
}

class TestExternalTools : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Only what the tests install can be found, so none of them can start a real application or terminal.
        const QString data = newTemporaryDirectory();
        // Some builds of Qt know the types of files only from here.
        QFile::link(u"/usr/share/mime"_s, data + u"/mime"_s);
        qputenv("XDG_DATA_DIRS", QFile::encodeName(data));
        qputenv("XDG_CONFIG_DIRS", QFile::encodeName(newTemporaryDirectory()));
        qunsetenv("DESKTOP_SESSION");
        // The app leaves the temporary files it opens to the system.
        qputenv("TMPDIR", QFile::encodeName(newTemporaryDirectory()));
        qputenv("PATH", QByteArray(QFile::encodeName(programs()) + ':' + qgetenv("PATH")));
    }

    void init()
    {
        install(u"xdg-open"_s, u"/bin/false"_s);
        install(u"konsole"_s, u"/bin/false"_s);
    }

    void cleanup()
    {
        QFile::remove(qEnvironmentVariable("XDG_CONFIG_HOME") + u"/kdeglobals"_s);
        QDir(qEnvironmentVariable("XDG_DATA_HOME") + u"/applications"_s).removeRecursively();
        QFile::remove(qEnvironmentVariable("XDG_CONFIG_HOME") + u"/mimeapps.list"_s);
    }

    void difftoolShowsWhatACommitChanged();
    void difftoolShowsUncommittedWork();
    void difftoolFollowsTheComparison();
    void difftoolOpensFromTheViewer();
    void difftoolFailureIsReported_data();
    void difftoolFailureIsReported();
    void differencesAreNoFailure();
    void difftoolDoesNotHoldUpTheWindow();
    void editOpensTheWorkingCopy();
    void editNeedsAWorkingCopy();
    void editPrefersATextEditor();
    void missingApplicationIsReported();
    void oldVersionOpensAsTemporaryFile();
    void oldVersionCanBeSaved();
    void savedVersionIsAsCheckedOut();
    void failedSaveIsReported();
    void terminalOpensAtTheRoot();
    void chosenTerminalIsUsed();
    void toolsWorkInTheCommitWindow();
    void toolsWorkInTheHistoryWindow();
    void gridCanBeFilteredByFile();
};

void TestExternalTools::difftoolShowsWhatACommitChanged()
{
    TestRepository repository;
    repository.write(u"old name"_s, "1\n2\n3\n4\n5\n");
    repository.commit(u"First"_s);
    repository.git({u"mv"_s, u"old name"_s, u"new *"_s});
    repository.write(u"new *"_s, "1\n2\n3\n4\nfive\n");
    repository.write(u"new other"_s, "other\n");
    repository.commit(u"Second"_s);
    const Stub tool;
    useDifftool(repository, tool);
    AppDriver app({repository.path()});
    openDiff(app);

    chooseFile(app, u"new *"_s);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "1\n2\n3\n4\n5\n1\n2\n3\n4\nfive\n");
    tool.forget();

    // The first commit is compared with nothing.
    app.press(Qt::CTRL | Qt::Key_1);
    app.clickCommit(u"First"_s);
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(files(app).join(u' ').contains(u"old name"_s));
    chooseFile(app, u"old name"_s);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "1\n2\n3\n4\n5\n");
    QCOMPARE(tool.arguments().value(0), u"/dev/null"_s);
    QCOMPARE(app.message(), QString());
}

void TestExternalTools::difftoolShowsUncommittedWork()
{
    const TestRepository repository = story();
    repository.write(u"story"_s, "staged\n");
    repository.git({u"add"_s, u"story"_s});
    repository.write(u"story"_s, "on disk\n");
    repository.write(u"extra"_s, "untracked\n");
    const Stub tool;
    useDifftool(repository, tool);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.workingRows().size(), 2);

    app.clickCommit(u"Commit index"_s);
    openDiff(app);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "two\nstaged\n");
    tool.forget();

    app.press(Qt::CTRL | Qt::Key_1);
    app.clickCommit(u"Working directory"_s);
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_COMPARE(files(app).size(), 2);
    chooseFile(app, u"story"_s);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "staged\non disk\n");
    tool.forget();

    chooseFile(app, u"extra"_s);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "untracked\n");
    QCOMPARE(tool.arguments().value(0), u"/dev/null"_s);
}

void TestExternalTools::difftoolFollowsTheComparison()
{
    const TestRepository repository = story();
    repository.write(u"story"_s, "on disk\n");
    const Stub tool;
    useDifftool(repository, tool);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);

    app.clickCommit(u"Second"_s);
    app.clickCommit(u"First"_s, Qt::ControlModifier);
    openDiff(app);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "two\none\n");
    tool.forget();

    // From the working directory to a commit, which Git can only compare the other way round.
    app.press(Qt::CTRL | Qt::Key_1);
    app.clickCommit(u"Working directory"_s);
    app.clickCommit(u"First"_s, Qt::ControlModifier);
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(shownText(app).contains(u"-on disk"_s));
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "on disk\none\n");
}

void TestExternalTools::difftoolOpensFromTheViewer()
{
    const TestRepository repository = story();
    const Stub tool;
    useDifftool(repository, tool);
    AppDriver app({repository.path()});
    openDiff(app);
    QTRY_VERIFY(app.shows(u"diffText"_s));
    app.find(u"diffText"_s)->setFocus();

    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    tool.forget();

    // Once there is a search, the key continues it.
    app.press(Qt::CTRL | Qt::Key_F);
    QTest::keyClicks(app.find<QLineEdit>(u"findField"_s), u"o"_s);
    app.press(Qt::Key_Escape);
    const int before = app.find<QPlainTextEdit>(u"diffText"_s)->textCursor().position();
    app.press(Qt::Key_F3);
    QVERIFY(app.find<QPlainTextEdit>(u"diffText"_s)->textCursor().position() != before);
    // The list still opens the difftool. Had the viewer started one before, its files would be noted first.
    chooseFile(app, u"story"_s);
    QVERIFY(!tool.wasStarted());
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
}

void TestExternalTools::difftoolFailureIsReported_data()
{
    QTest::addColumn<QStringList>("settings");
    QTest::addColumn<QString>("explanation");

    QTest::newRow("not configured") << QStringList{} << u"No difftool is configured"_s;
    QTest::newRow("missing") << QStringList{u"diff.tool=stub"_s, u"difftool.stub.cmd=/nonexistent/tool"_s} << u"/nonexistent/tool"_s;
    QTest::newRow("failing") << QStringList{u"diff.tool=stub"_s, u"difftool.stub.cmd=echo 'no display' >&2; exit 1"_s} << u"no display"_s;
}

void TestExternalTools::difftoolFailureIsReported()
{
    QFETCH(const QStringList, settings);
    QFETCH(const QString, explanation);
    const TestRepository repository = story();
    for (const QString &setting : settings) {
        repository.git({u"config"_s, setting.section(u'=', 0, 0), setting.section(u'=', 1)});
    }
    AppDriver app({repository.path()});
    openDiff(app);

    app.press(Qt::Key_F3);

    QTRY_VERIFY(app.message().contains(u"The difftool could not show “story”."_s));
    QVERIFY2(app.message().contains(explanation), qPrintable(app.message()));
}

void TestExternalTools::differencesAreNoFailure()
{
    // Like diff itself, some tools report differences with their exit code.
    const TestRepository repository = story();
    const Stub silent("exit 1\n");
    useDifftool(repository, silent);
    AppDriver app({repository.path()});
    openDiff(app);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(silent.wasStarted());

    // The first message to appear is the one about a later failure.
    MessageRecorder recorder(app.window()->findChild<KMessageWidget *>(u"messageBanner"_s));
    const Stub failing("sleep 0.5; echo broken >&2; exit 1\n");
    useDifftool(repository, failing);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(app.message().contains(u"broken"_s));
    QCOMPARE(recorder.messages.size(), 1);
}

void TestExternalTools::difftoolDoesNotHoldUpTheWindow()
{
    const TestRepository repository = story();
    const Stub tool("while [ ! -e \"$(dirname \"$0\")/release\" ]; do sleep 0.05; done\necho noise; echo noise >&2\ntouch \"$(dirname \"$0\")/ended\"\n");
    useDifftool(repository, tool);
    {
        AppDriver app({repository.path()});
        openDiff(app);
        app.press(Qt::Key_F3);
        QTRY_VERIFY(tool.wasStarted());

        // The repository can still be used and changed.
        app.press(Qt::CTRL | Qt::Key_1);
        app.clickCommit(u"First"_s);
        QTRY_COMPARE(app.selectedSubjects(), QStringList{u"First"_s});
        QVERIFY(app.menuItem(u"Commands"_s, u"Create Branch…"_s)->isEnabled());

        QVERIFY(app.window()->close());
    }
    // The tool goes on without the window.
    QVERIFY(!QFile::exists(tool.path(u"ended"_s)));
    writeFile(tool.path(u"release"_s), {});
    QTRY_VERIFY(QFile::exists(tool.path(u"ended"_s)));
}

void TestExternalTools::editOpensTheWorkingCopy()
{
    TestRepository repository;
    repository.write(u"sub/notes #1.txt"_s, "old\n");
    repository.commit(u"First"_s);
    repository.write(u"sub/notes #1.txt"_s, "new\n");
    const Stub editor;
    useApplication(u"editor"_s, editor.program(), {u"text/plain"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1);
    app.clickCommit(u"First"_s);
    openDiff(app);
    chooseFile(app, u"notes"_s);

    app.press(Qt::Key_F4);

    QTRY_VERIFY(editor.wasStarted());
    QCOMPARE(editor.arguments(), QStringList{repository.path(u"sub/notes #1.txt"_s)});
    QCOMPARE(app.message(), QString());
}

void TestExternalTools::editNeedsAWorkingCopy()
{
    TestRepository repository;
    repository.write(u"gone"_s, "text\n");
    repository.write(u"kept"_s, "text\n");
    repository.commit(u"First"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"gone"_s});
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);
    app.clickCommit(u"First"_s);
    openDiff(app);

    chooseFile(app, u"gone"_s);
    QVERIFY(!offers(app, editEntry));
    QVERIFY(offers(app, saveEntry));
    chooseFile(app, u"kept"_s);
    QVERIFY(offers(app, editEntry));

    openInTree(app, u"gone"_s);
    QVERIFY(!offered(app, u"fileTree"_s, u"treeFileMenu"_s).contains(editEntry));
    openInTree(app, u"kept"_s);
    QVERIFY(offered(app, u"fileTree"_s, u"treeFileMenu"_s).contains(editEntry));
}

void TestExternalTools::editPrefersATextEditor()
{
    TestRepository repository;
    repository.write(u"page.html"_s, "<!DOCTYPE html><html></html>\n");
    repository.commit(u"First"_s);
    const Stub browser;
    const Stub editor;
    useApplication(u"browser"_s, browser.program(), {u"text/html"_s});
    install(u"xdg-open"_s, browser.program());
    useApplication(u"editor"_s, editor.program(), {u"text/plain"_s});
    AppDriver app({repository.path()});
    openInTree(app, u"page.html"_s);

    app.press(Qt::Key_F4);
    QTRY_VERIFY(editor.wasStarted());
    QVERIFY(!browser.wasStarted());

    // An old version is opened to look at.
    app.press(Qt::CTRL | Qt::Key_F3);
    QTRY_VERIFY(browser.wasStarted());
}

void TestExternalTools::missingApplicationIsReported()
{
    TestRepository repository;
    repository.write(u"notes.txt"_s, "text\n");
    repository.commit(u"First"_s);
    useApplication(u"editor"_s, u"/nonexistent/editor"_s, {u"text/plain"_s});
    AppDriver app({repository.path()});
    openInTree(app, u"notes.txt"_s);

    app.press(Qt::Key_F4);

    QTRY_VERIFY(app.message().contains(u"“notes.txt” could not be opened."_s));
    QVERIFY2(app.message().contains(u"editor.desktop"_s), qPrintable(app.message()));
}

void TestExternalTools::oldVersionOpensAsTemporaryFile()
{
    TestRepository repository;
    repository.write(u"sub/notes.txt"_s, "old\n");
    repository.commit(u"First"_s);
    repository.write(u"sub/notes.txt"_s, "new\n");
    repository.commit(u"Second"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"sub/notes.txt"_s});
    repository.commit(u"Third"_s);
    const Stub viewer;
    install(u"xdg-open"_s, viewer.program());
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    app.clickCommit(u"First"_s);
    openDiff(app);
    chooseFile(app, u"notes"_s);

    app.press(Qt::CTRL | Qt::Key_F3);
    QTRY_VERIFY(viewer.wasStarted());
    QCOMPARE(viewer.contents(), "old\n");
    const QFileInfo file(viewer.arguments().value(0));
    QCOMPARE(file.fileName(), u"notes.txt"_s);
    QVERIFY(!file.filePath().startsWith(repository.path()));
    // Changes to it would go nowhere, so it can't be changed by mistake.
    QVERIFY(!(file.permissions() & QFile::WriteOwner));
    viewer.forget();

    // For a deleted file, it is the version that was deleted.
    app.press(Qt::CTRL | Qt::Key_1);
    app.clickCommit(u"Third"_s);
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(shownText(app).contains(u"-new"_s));
    app.press(Qt::CTRL | Qt::Key_F3);
    QTRY_VERIFY(viewer.wasStarted());
    QCOMPARE(viewer.contents(), "new\n");
}

namespace
{
/// Answers the dialog that asks where to save a file.
void saveAs(const AppDriver &app, const QString &path)
{
    QTRY_VERIFY(app.shows(u"saveFileDialog"_s));
    auto *dialog = app.find<QFileDialog>(u"saveFileDialog"_s);
    auto *edit = dialog->findChild<QLineEdit *>(u"fileNameEdit"_s);
    QVERIFY(edit);
    edit->setText(path);
    QTest::keyClick(edit, Qt::Key_Return);
    QTRY_VERIFY(!app.shows(u"saveFileDialog"_s));
}

void chooseInTree(const AppDriver &app, const QString &entry)
{
    auto *tree = app.find<QTreeView>(u"fileTree"_s);
    const QPoint position = tree->visualRect(tree->currentIndex()).center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, tree->viewport()->mapToGlobal(position));
    QApplication::sendEvent(tree->viewport(), &event);
    app.choose(u"treeFileMenu"_s, entry);
}
}

void TestExternalTools::oldVersionCanBeSaved()
{
    TestRepository repository;
    const QByteArray bytes("\0\r\n\xff binary", 11);
    repository.write(u"data"_s, bytes);
    repository.commit(u"First"_s);
    repository.write(u"data"_s, "new\n");
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);
    app.clickCommit(u"First"_s);
    openInTree(app, u"data"_s);

    chooseInTree(app, saveEntry);
    QTRY_VERIFY(app.shows(u"saveFileDialog"_s));
    QCOMPARE(app.find<QFileDialog>(u"saveFileDialog"_s)->findChild<QLineEdit *>(u"fileNameEdit"_s)->text(), u"data"_s);
    const QString target = newTemporaryDirectory() + u"/copy"_s;
    saveAs(app, target);

    QTRY_COMPARE(readFile(target), bytes);
    QCOMPARE(readFile(repository.path(u"data"_s)), "new\n");
    QCOMPARE(repository.git({u"status"_s, u"--porcelain"_s}), QString());
}

void TestExternalTools::savedVersionIsAsCheckedOut()
{
    TestRepository repository;
    repository.write(u".gitattributes"_s, "*.txt text eol=crlf\n");
    repository.write(u"notes.txt"_s, "one\r\ntwo\r\n");
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openInTree(app, u"notes.txt"_s);

    chooseInTree(app, saveEntry);
    const QString target = newTemporaryDirectory() + u"/copy"_s;
    saveAs(app, target);

    QTRY_COMPARE(readFile(target), "one\r\ntwo\r\n");
}

void TestExternalTools::failedSaveIsReported()
{
    const TestRepository repository = story();
    AppDriver app({repository.path()});
    openInTree(app, u"story"_s);
    QTRY_COMPARE(shownText(app), u"two"_s);
    const QString id = repository.id(u"HEAD:story"_s);
    QVERIFY(QFile::remove(repository.path(u".git/objects/%1/%2"_s.arg(id.first(2), id.sliced(2)))));

    chooseInTree(app, saveEntry);
    const QString target = newTemporaryDirectory() + u"/copy"_s;
    saveAs(app, target);

    QTRY_VERIFY(app.message().contains(u"“story” could not be saved."_s));
    QVERIFY2(app.message().contains(id), qPrintable(app.message()));
    QVERIFY(!QFile::exists(target));
}

void TestExternalTools::terminalOpensAtTheRoot()
{
    TestRepository repository;
    repository.write(u"sub/file"_s, "1\n2\n3\n");
    repository.commit(u"First"_s);
    const Stub terminal;
    install(u"konsole"_s, terminal.program());
    AppDriver app({repository.path(u"sub"_s)});
    QTRY_COMPARE(app.subjects().size(), 1);

    app.press(Qt::CTRL | Qt::Key_G);
    QTRY_VERIFY(terminal.wasStarted());
    QCOMPARE(terminal.folder(), repository.path());
    QCOMPARE(app.message(), QString());
    terminal.forget();

    // In the viewer, the same key goes to a line.
    openDiff(app);
    QTRY_VERIFY(app.shows(u"diffText"_s));
    app.find(u"diffText"_s)->setFocus();
    app.press(Qt::CTRL | Qt::Key_G);
    QTRY_VERIFY(app.shows(u"lineField"_s));
    QVERIFY(!terminal.wasStarted());

    app.press(Qt::Key_Escape);
    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_W);
    QVERIFY(!app.menuItem(u"Tools"_s, u"Open Terminal"_s)->isEnabled());
}

void TestExternalTools::chosenTerminalIsUsed()
{
    const TestRepository repository = story();
    const Stub chosen;
    useTerminal(u"'%1' --new-window"_s.arg(chosen.program()));
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);

    // The one chosen in the desktop's settings is preferred, also if it changes while the app is open.
    app.press(Qt::CTRL | Qt::Key_G);
    QTRY_VERIFY(chosen.wasStarted());
    QCOMPARE(chosen.arguments(), QStringList{u"--new-window"_s});

    useTerminal(u"/nonexistent/terminal"_s);
    app.press(Qt::CTRL | Qt::Key_G);

    QTRY_VERIFY(app.message().contains(u"The terminal could not be opened."_s));
    QVERIFY2(app.message().contains(u"/nonexistent/terminal"_s), qPrintable(app.message()));
}

void TestExternalTools::toolsWorkInTheCommitWindow()
{
    const TestRepository repository = story();
    repository.write(u"story"_s, "staged\n");
    repository.git({u"add"_s, u"story"_s});
    repository.write(u"story"_s, "on disk\n");
    const Stub tool;
    const Stub editor;
    useDifftool(repository, tool);
    useApplication(u"editor"_s, editor.program(), {u"text/plain"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(app.shows(u"commitWindow"_s));
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
    QTRY_COMPARE(files(app, u"unstagedFiles"_s).size(), 1);

    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "staged\non disk\n");
    tool.forget();

    app.press(Qt::CTRL | Qt::Key_3);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "two\nstaged\n");

    app.press(Qt::Key_F4);
    QTRY_VERIFY(editor.wasStarted());
    QCOMPARE(editor.arguments(), QStringList{repository.path(u"story"_s)});
}

void TestExternalTools::toolsWorkInTheHistoryWindow()
{
    const TestRepository repository = story();
    const Stub tool;
    const Stub editor;
    useDifftool(repository, tool);
    useApplication(u"editor"_s, editor.program(), {u"text/plain"_s});
    AppDriver app({repository.path()});
    openDiff(app);
    app.press(Qt::Key_H);
    QTRY_VERIFY(app.shows(u"fileHistoryWindow"_s));
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"fileHistoryWindow"_s)));
    QTRY_VERIFY(shownText(app).contains(u"+two"_s) && app.find(u"diffText"_s)->window()->objectName() == u"fileHistoryWindow"_s);

    app.press(Qt::CTRL | Qt::Key_3);
    app.press(Qt::Key_F3);
    QTRY_VERIFY(tool.wasStarted());
    QCOMPARE(tool.contents(), "one\ntwo\n");

    app.press(Qt::Key_F4);
    QTRY_VERIFY(editor.wasStarted());
    QCOMPARE(editor.arguments(), QStringList{repository.path(u"story"_s)});
}

void TestExternalTools::gridCanBeFilteredByFile()
{
    TestRepository repository = story();
    repository.commit(u"Unrelated"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);
    app.clickCommit(u"Second"_s);
    openDiff(app);

    app.press(Qt::Key_F);
    QTRY_COMPARE(app.subjects(), (QStringList{u"Second"_s, u"First"_s}));

    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_H);
    QTRY_COMPARE(app.subjects().size(), 3);
    app.clickCommit(u"Second"_s);
    openInTree(app, u"story"_s);
    app.press(Qt::Key_F);
    QTRY_COMPARE(app.subjects(), (QStringList{u"Second"_s, u"First"_s}));
}

APP_TEST_MAIN(TestExternalTools)
#include "test_externaltools.moc"
