#include "app/application.h"
#include "app/commandregistry.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"
#include "windows/secondarywindow.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QPlainTextEdit>
#include <QTabWidget>

using namespace Qt::StringLiterals;

namespace
{
struct Key {
    QKeySequence keys;
    QString command;
};
}

/**
 * The spec's table of keys: which command each one runs, for every panel that can have the focus.
 *
 * What the commands do is tested elsewhere. Here they are only recorded, and all of them are enabled, so that a key which
 * belongs to two of them would be noticed.
 */
class TestDefaultShortcuts : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void cleanup();
    void windowKeysWorkFromEveryPanel_data();
    void windowKeysWorkFromEveryPanel();
    void gridKeys();
    void leftPanelKeys();
    void fileListKeys_data();
    void fileListKeys();
    void viewerKeys_data();
    void viewerKeys();
    void commitWindowKeys_data();
    void commitWindowKeys();
    void commitWindowPanelKeys();
    void lettersAreTypedInTextFields_data();
    void lettersAreTypedInTextFields();

private:
    /// Moves the focus to the widget with this name, in the tab of the main window with this number if that isn't -1.
    QWidget *focus(const QString &widget, int tab);
    void openCommitWindow();
    /// Records the window's commands from now on, instead of running them.
    void record(CommandRegistry *commands, QWidget *window);
    void check(const QList<Key> &keys);

    std::unique_ptr<TestRepository> m_repository;
    std::unique_ptr<AppDriver> m_app;
    QList<QAction *> m_actions;
    QStringList m_ran;
};

void TestDefaultShortcuts::init()
{
    m_repository = std::make_unique<TestRepository>(Fixtures::linear());
    m_repository->write(u"file.txt"_s, "one\n");
    m_repository->git({u"add"_s, u"file.txt"_s});
    m_repository->commit(u"Add a file"_s);
    m_repository->write(u"staged.txt"_s, "one\ntwo\n");
    m_repository->git({u"add"_s, u"staged.txt"_s});
    m_repository->write(u"unstaged.txt"_s, "one\ntwo\n");
    m_app = std::make_unique<AppDriver>(QStringList{m_repository->path()});
    QTRY_COMPARE(m_app->subjects().size(), 4);
}

void TestDefaultShortcuts::cleanup()
{
    m_app.reset();
    m_actions.clear();
    m_ran.clear();
}

QWidget *TestDefaultShortcuts::focus(const QString &widget, int tab)
{
    if (tab >= 0) {
        m_app->window()->detailTabs()->setCurrentIndex(tab);
    }
    [&] { QTRY_VERIFY2(m_app->shows(widget), qPrintable(widget)); }();
    QWidget *found = m_app->find(widget);
    if (found) {
        found->setFocus();
    }
    return found;
}

void TestDefaultShortcuts::openCommitWindow()
{
    m_app->press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(m_app->shows(u"commitWindow"_s));
    QTRY_COMPARE(QApplication::activeWindow(), m_app->find(u"commitWindow"_s));
    QTRY_VERIFY(m_app->shows(u"diffText"_s) && !m_app->find<QPlainTextEdit>(u"diffText"_s)->toPlainText().isEmpty());
    record(m_app->find<SecondaryWindow>(u"commitWindow"_s)->commands(), m_app->find(u"commitWindow"_s));
}

void TestDefaultShortcuts::record(CommandRegistry *commands, QWidget *window)
{
    m_actions.clear();
    QList<QAction *> all = window->actions();
    const QList<QWidget *> widgets = window->findChildren<QWidget *>();
    for (const QWidget *widget : widgets) {
        all += widget->actions();
    }
    for (QAction *action : std::as_const(all)) {
        // Only commands have such a name.
        if (action->objectName().contains(u'.') && !m_actions.contains(action)) {
            m_actions << action;
            disconnect(action, &QAction::triggered, commands, nullptr);
            connect(action, &QAction::triggered, this, [this, action] {
                m_ran << action->objectName();
            });
        }
    }
    QVERIFY(m_actions.size() > 20);
}

void TestDefaultShortcuts::check(const QList<Key> &keys)
{
    QStringList wrong;
    for (const auto &[sequence, command] : keys) {
        for (QAction *action : std::as_const(m_actions)) {
            action->setEnabled(true);
        }
        m_ran.clear();
        m_app->press(sequence);
        if (m_ran != QStringList{command}) {
            wrong << u"%1 ran “%2” instead of “%3”"_s.arg(sequence.toString(), m_ran.join(u", "_s), command);
        }
    }
    QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u"; "_s)));
}

void TestDefaultShortcuts::windowKeysWorkFromEveryPanel_data()
{
    QTest::addColumn<QString>("widget");
    QTest::addColumn<int>("tab");
    QTest::newRow("grid") << u"revisionGrid"_s << -1;
    QTest::newRow("left panel") << u"refsTree"_s << -1;
    QTest::newRow("commit details") << u"commitView"_s << 0;
    QTest::newRow("changed files") << u"fileList"_s << 1;
    QTest::newRow("diff") << u"diffText"_s << 1;
    QTest::newRow("file tree") << u"fileTree"_s << 2;
    QTest::newRow("a text field") << u"refsSearch"_s << -1;
}

void TestDefaultShortcuts::windowKeysWorkFromEveryPanel()
{
    QFETCH(const QString, widget);
    QFETCH(const int, tab);
    focus(widget, tab);
    record(m_app->window()->commands(), m_app->window());

    QList<Key> keys{
        {Qt::CTRL | Qt::Key_O, u"repository.open"_s},
        {Qt::CTRL | Qt::Key_W, u"repository.close"_s},
        {Qt::Key_F5, u"repository.refresh"_s},
        {Qt::CTRL | Qt::Key_Comma, u"application.settings"_s},
        {Qt::CTRL | Qt::Key_0, u"navigate.leftPanel"_s},
        {Qt::CTRL | Qt::Key_1, u"navigate.grid"_s},
        {Qt::CTRL | Qt::Key_2, u"navigate.commitTab"_s},
        {Qt::CTRL | Qt::Key_3, u"navigate.diffTab"_s},
        {Qt::CTRL | Qt::Key_4, u"navigate.fileTreeTab"_s},
        {Qt::CTRL | Qt::Key_Tab, u"navigate.nextTab"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_Tab, u"navigate.previousTab"_s},
        {Qt::CTRL | Qt::ALT | Qt::Key_C, u"view.leftPanel"_s},
        {Qt::CTRL | Qt::Key_Space, u"commit.open"_s},
        {Qt::CTRL | Qt::Key_Period, u"branch.checkOut"_s},
        {Qt::CTRL | Qt::Key_B, u"branch.create"_s},
        {Qt::CTRL | Qt::Key_T, u"tag.create"_s},
        {Qt::CTRL | Qt::Key_M, u"branch.merge"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_E, u"branch.rebase"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_F, u"navigate.findFile"_s},
        {Qt::CTRL | Qt::Key_Down, u"remote.pull"_s},
        {Qt::CTRL | Qt::Key_Up, u"remote.push"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_Down, u"remote.quickFetch"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_P, u"remote.quickPull"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_Up, u"remote.quickPush"_s},
        {Qt::Key_F8, u"remote.defaultPull"_s},
        {Qt::CTRL | Qt::ALT | Qt::Key_Up, u"stash.create"_s},
        {Qt::CTRL | Qt::ALT | Qt::Key_Down, u"stash.popLatest"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_G, u"navigate.goToCommit"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_C, u"navigate.currentCommit"_s},
    };
    if (widget != u"diffText"_s) { // There, these mean something else.
        keys << Key{Qt::CTRL | Qt::Key_G, u"repository.terminal"_s} << Key{Qt::CTRL | Qt::Key_E, u"navigate.quickFilter"_s};
    }
    check(keys);
}

void TestDefaultShortcuts::gridKeys()
{
    focus(u"revisionGrid"_s, -1);
    record(m_app->window()->commands(), m_app->window());
    check({
        {Qt::CTRL | Qt::Key_P, u"grid.parent"_s},
        {Qt::CTRL | Qt::Key_N, u"grid.child"_s},
        {Qt::CTRL | Qt::Key_Left, u"grid.firstParent"_s},
        {Qt::CTRL | Qt::Key_Right, u"grid.lastParent"_s},
        {Qt::ALT | Qt::Key_Left, u"navigate.back"_s},
        {Qt::ALT | Qt::Key_Right, u"navigate.forward"_s},
        {Qt::ALT | Qt::Key_Down, u"grid.nextMatch"_s},
        {Qt::ALT | Qt::Key_Up, u"grid.previousMatch"_s},
        {Qt::CTRL | Qt::Key_Backslash, u"grid.toggleWorkingDirectory"_s},
        {Qt::CTRL | Qt::Key_D, u"compare.workingDirectory"_s},
        {Qt::CTRL | Qt::Key_L, u"compare.selectBase"_s},
        {Qt::CTRL | Qt::Key_R, u"compare.toBase"_s},
        {Qt::Key_F2, u"commit.renameBranch"_s},
        {Qt::Key_Delete, u"commit.deleteRef"_s},
        {Qt::CTRL | Qt::Key_X, u"commit.fixup"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_X, u"commit.squash"_s},
        {Qt::CTRL | Qt::Key_I, u"grid.filter"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_I, u"grid.clearFilter"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_H, u"grid.clearPathFilter"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_A, u"grid.allBranches"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_U, u"grid.currentBranch"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_T, u"grid.matchingBranches"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_R, u"grid.remoteBranches"_s},
        {Qt::CTRL | Qt::ALT | Qt::Key_T, u"grid.tags"_s},
    });
}

void TestDefaultShortcuts::leftPanelKeys()
{
    focus(u"refsTree"_s, -1);
    record(m_app->window()->commands(), m_app->window());
    check({
        {Qt::Key_F2, u"ref.rename"_s},
        {Qt::Key_Delete, u"ref.delete"_s},
        {Qt::Key_F3, u"refs.search"_s},
    });
}

void TestDefaultShortcuts::fileListKeys_data()
{
    QTest::addColumn<QString>("widget");
    QTest::addColumn<int>("tab");
    QTest::newRow("Diff tab") << u"fileList"_s << 1;
    QTest::newRow("File tree tab") << u"fileTree"_s << 2;
}

void TestDefaultShortcuts::fileListKeys()
{
    QFETCH(const QString, widget);
    QFETCH(const int, tab);
    focus(widget, tab);
    record(m_app->window()->commands(), m_app->window());
    QList<Key> keys{
        {Qt::Key_F3, u"file.difftool"_s},
        {Qt::Key_F4, u"file.edit"_s},
        {Qt::CTRL | Qt::Key_F3, u"file.openTemporary"_s},
        {Qt::Key_H, u"file.history"_s},
        {Qt::Key_B, u"file.blame"_s},
        {Qt::Key_F, u"file.filterGrid"_s},
    };
    if (tab == 1) {
        keys << Key{Qt::Key_T, u"file.showInTree"_s};
        keys << Key{Qt::Key_S, u"staging.stage"_s} << Key{Qt::Key_U, u"staging.unstage"_s} << Key{Qt::Key_R, u"staging.discard"_s};
    }
    check(keys);
}

namespace
{
const QList<Key> &readingKeys()
{
    static const QList<Key> keys{
        {Qt::CTRL | Qt::Key_F, u"viewer.find"_s},
        {Qt::Key_F3, u"viewer.findNext"_s},
        {Qt::SHIFT | Qt::Key_F3, u"viewer.findPrevious"_s},
        {Qt::CTRL | Qt::Key_G, u"viewer.goToLine"_s},
        {Qt::ALT | Qt::Key_Down, u"viewer.nextChange"_s},
        {Qt::ALT | Qt::Key_Up, u"viewer.previousChange"_s},
        {Qt::CTRL | Qt::Key_Plus, u"viewer.moreContext"_s},
        {Qt::CTRL | Qt::Key_Minus, u"viewer.lessContext"_s},
        {Qt::CTRL | Qt::Key_E, u"viewer.toggleEntireFile"_s},
        {Qt::Key_X, u"viewer.toggleSyntax"_s},
        {Qt::CTRL | Qt::Key_D, u"viewer.toggleWords"_s},
        {Qt::CTRL | Qt::SHIFT | Qt::Key_W, u"viewer.toggleWhitespace"_s},
    };
    return keys;
}

/// Those for lines and hunks of uncommitted changes.
const QList<Key> &stagingKeys()
{
    static const QList<Key> keys{
        {Qt::Key_S, u"staging.stageLines"_s},
        {Qt::Key_U, u"staging.unstageLines"_s},
        {Qt::Key_R, u"staging.discardLines"_s},
        {Qt::SHIFT | Qt::Key_S, u"staging.stageHunk"_s},
        {Qt::SHIFT | Qt::Key_U, u"staging.unstageHunk"_s},
        {Qt::SHIFT | Qt::Key_R, u"staging.discardHunk"_s},
    };
    return keys;
}
}

void TestDefaultShortcuts::viewerKeys_data()
{
    QTest::addColumn<int>("tab");
    QTest::newRow("Diff tab") << 1;
    QTest::newRow("File tree tab") << 2;
}

void TestDefaultShortcuts::viewerKeys()
{
    QFETCH(const int, tab);
    m_app->clickCommit(u"Add a file"_s);
    if (tab == 2) {
        const auto *tree = qobject_cast<QAbstractItemView *>(focus(u"fileTree"_s, tab));
        QTRY_VERIFY(tree->model()->rowCount() > 0);
        m_app->press(Qt::Key_Down);
    }
    focus(u"diffText"_s, tab);
    record(m_app->window()->commands(), m_app->window());
    check(tab == 1 ? readingKeys() + stagingKeys() : readingKeys());
}

void TestDefaultShortcuts::commitWindowKeys_data()
{
    QTest::addColumn<QString>("widget");
    QTest::newRow("unstaged files") << u"unstagedFiles"_s;
    QTest::newRow("staged files") << u"stagedFiles"_s;
    QTest::newRow("diff") << u"diffText"_s;
    QTest::newRow("message") << u"commitMessage"_s;
}

void TestDefaultShortcuts::commitWindowKeys()
{
    QFETCH(const QString, widget);
    openCommitWindow();
    m_app->find(widget)->setFocus();
    check({
        {Qt::CTRL | Qt::Key_1, u"commitWindow.goToUnstaged"_s},
        {Qt::CTRL | Qt::Key_2, u"commitWindow.goToDiff"_s},
        {Qt::CTRL | Qt::Key_3, u"commitWindow.goToStaged"_s},
        {Qt::CTRL | Qt::Key_4, u"commitWindow.goToMessage"_s},
        {Qt::CTRL | Qt::Key_S, u"commitWindow.stageAll"_s},
        {Qt::CTRL | Qt::Key_N, u"commitWindow.nextFile"_s},
        {Qt::CTRL | Qt::Key_P, u"commitWindow.previousFile"_s},
        {Qt::Key_F5, u"commitWindow.refresh"_s},
        {Qt::CTRL | Qt::Key_Return, u"commitWindow.commit"_s},
        {Qt::CTRL | Qt::Key_W, u"window.close"_s},
    });
}

void TestDefaultShortcuts::commitWindowPanelKeys()
{
    openCommitWindow();
    const QList<Key> tools{
        {Qt::Key_F3, u"file.difftool"_s},
        {Qt::Key_F4, u"file.edit"_s},
        {Qt::CTRL | Qt::Key_F3, u"file.openTemporary"_s},
    };
    m_app->find(u"unstagedFiles"_s)->setFocus();
    check(tools + QList<Key>{{Qt::Key_S, u"staging.stage"_s}, {Qt::Key_R, u"staging.discard"_s}});
    m_app->find(u"stagedFiles"_s)->setFocus();
    check(tools + QList<Key>{{Qt::Key_U, u"staging.unstage"_s}});
    QTRY_VERIFY(m_app->shows(u"diffText"_s)); // The other list's file is being read.
    m_app->find(u"diffText"_s)->setFocus();
    check(readingKeys() + stagingKeys());
}

void TestDefaultShortcuts::lettersAreTypedInTextFields_data()
{
    QTest::addColumn<QString>("field");
    QTest::addColumn<int>("tab");
    QTest::newRow("left panel") << u"refsSearch"_s << -1;
    QTest::newRow("grid") << u"quickFilter"_s << -1;
    QTest::newRow("changed files") << u"fileFilter"_s << 1;
    QTest::newRow("file tree") << u"fileSearch"_s << 2;
    QTest::newRow("commit message") << u"commitMessage"_s << -2;
}

void TestDefaultShortcuts::lettersAreTypedInTextFields()
{
    QFETCH(const QString, field);
    QFETCH(const int, tab);
    if (tab == -2) {
        openCommitWindow();
        m_app->find(field)->setFocus();
    } else {
        focus(field, tab);
        record(m_app->window()->commands(), m_app->window());
    }
    for (QAction *action : std::as_const(m_actions)) {
        action->setEnabled(true);
    }
    QWidget *widget = m_app->find(field);
    const QString letters = u"abcdefghijklmnopqrstuvwxyzHBTFSURX"_s;
    QTest::keyClicks(widget, letters);
    QVERIFY2(m_ran.isEmpty(), qPrintable(m_ran.join(u", "_s)));
    const auto *text = qobject_cast<QPlainTextEdit *>(widget);
    QCOMPARE(text ? text->toPlainText() : widget->property("text").toString(), letters);
    m_app->press(Qt::Key_Delete);
    QVERIFY2(m_ran.isEmpty(), qPrintable(m_ran.join(u", "_s)));
}

APP_TEST_MAIN(TestDefaultShortcuts)
#include "test_defaultshortcuts.moc"
