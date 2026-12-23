#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KMessageWidget>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QWindow>

using namespace Qt::StringLiterals;

/// The Settings dialog, in which every command's keys can be changed.
class TestShortcutEditor : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void cleanup();
    void showsTheKeysOfEveryWindow();
    void changedKeyWorksAtOnceAndAfterARestart();
    void defaultKeysDontClash();
    void namesTellCommandsApart();
    void reportsAClashInTheSamePlace();
    void allowsTheSameKeyInDifferentPlaces();
    void reportsAClashInAWindowThatIsClosed();
    void keyCanBeTakenFromTheOtherCommand();
    void cancelChangesNothing();
    void keyCanBeRemovedAndRestored();
    void restoreDefaultsAppliesToAll();
    void changesReachAnOpenWindow();
    void alternativeKeyWorks();
    void searchFindsCommandsAndKeys();
    void worksWithTheKeyboardOnly();

private:
    /// Opens the dialog with Ctrl+,.
    void open();
    /// The rows shown, as "group: command".
    QStringList rows() const;
    QTreeWidgetItem *row(const QString &group, const QString &command) const;
    /// The keys shown beside a command.
    QString keys(const QString &group, const QString &command) const;
    /// Records a key for a command, as its shortcut or as the alternative.
    void record(const QString &group, const QString &command, const QKeySequence &keys, const QString &field = u"shortcut"_s);
    void press(QDialogButtonBox::StandardButton button);
    bool canAccept() const;
    /// The explanation of a clash, or empty if none is shown.
    QString clash() const;

    std::unique_ptr<TestRepository> m_repository;
    std::unique_ptr<AppDriver> m_app;
};

void TestShortcutEditor::init()
{
    m_repository = std::make_unique<TestRepository>(Fixtures::linear());
    m_app = std::make_unique<AppDriver>(QStringList{m_repository->path()});
    QTRY_COMPARE(m_app->subjects().size(), 3);
}

void TestShortcutEditor::cleanup()
{
    m_app.reset();
}

void TestShortcutEditor::open()
{
    m_app->press(Qt::CTRL | Qt::Key_Comma);
    QTRY_VERIFY(m_app->shows(u"settingsDialog"_s));
    QTRY_COMPARE(QApplication::activeWindow(), m_app->find(u"settingsDialog"_s));
}

QStringList TestShortcutEditor::rows() const
{
    QStringList rows;
    const auto *list = m_app->find<QTreeWidget>(u"shortcutList"_s);
    for (int group = 0; group < list->topLevelItemCount(); ++group) {
        const QTreeWidgetItem *heading = list->topLevelItem(group);
        for (int i = 0; i < heading->childCount(); ++i) {
            if (!heading->isHidden() && !heading->child(i)->isHidden()) {
                rows << heading->text(0) + u": "_s + heading->child(i)->text(0);
            }
        }
    }
    return rows;
}

QTreeWidgetItem *TestShortcutEditor::row(const QString &group, const QString &command) const
{
    const auto *list = m_app->find<QTreeWidget>(u"shortcutList"_s);
    const QList<QTreeWidgetItem *> found = list->findItems(command, Qt::MatchExactly | Qt::MatchRecursive);
    for (QTreeWidgetItem *item : found) {
        if (item->parent() && item->parent()->text(0) == group) {
            return item;
        }
    }
    return nullptr;
}

QString TestShortcutEditor::keys(const QString &group, const QString &command) const
{
    const QTreeWidgetItem *item = row(group, command);
    return item ? item->text(1) : u"not listed"_s;
}

void TestShortcutEditor::record(const QString &group, const QString &command, const QKeySequence &keys, const QString &field)
{
    QTreeWidgetItem *item = row(group, command);
    QVERIFY2(item, qPrintable(command));
    item->treeWidget()->setCurrentItem(item);
    auto *button = m_app->find(field)->findChild<QPushButton *>();
    QVERIFY(button);
    button->click();
    const QKeyCombination key = keys[0];
    QTest::keyClick(button->window()->windowHandle(), key.key(), key.keyboardModifiers());
}

void TestShortcutEditor::press(QDialogButtonBox::StandardButton button)
{
    auto *buttons = m_app->find(u"settingsDialog"_s)->findChild<QDialogButtonBox *>();
    QTest::mouseClick(buttons->button(button), Qt::LeftButton);
}

bool TestShortcutEditor::canAccept() const
{
    return m_app->find(u"settingsDialog"_s)->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled();
}

QString TestShortcutEditor::clash() const
{
    const auto *message = m_app->find<KMessageWidget>(u"shortcutClash"_s);
    return message ? message->text() : QString();
}

void TestShortcutEditor::showsTheKeysOfEveryWindow()
{
    open();
    QCOMPARE(keys(u"Main window"_s, u"Refresh"_s), u"F5"_s);
    QCOMPARE(keys(u"Main window"_s, u"Settings…"_s), u"Ctrl+,"_s);
    QCOMPARE(keys(u"Commits"_s, u"Go to Parent"_s), u"Ctrl+P"_s);
    QCOMPARE(keys(u"Left panel"_s, u"Open Worktree"_s), u"Return, Enter"_s);
    QCOMPARE(keys(u"File lists"_s, u"File History"_s), u"H"_s);
    QCOMPARE(keys(u"Text and diff viewer"_s, u"Syntax Colors"_s), u"X"_s);
    // These windows aren't open.
    QCOMPARE(keys(u"Commit window"_s, u"Stage All"_s), u"Ctrl+S"_s);
    QCOMPARE(keys(u"Commit window: unstaged files"_s, u"Stage"_s), u"S"_s);
    QCOMPARE(keys(u"Commit window: staged files"_s, u"Unstage"_s), u"U"_s);
    QCOMPARE(keys(u"Commit window: diff"_s, u"Stage Hunk"_s), u"Shift+S"_s);
    QCOMPARE(keys(u"File History window"_s, u"Go to Blame"_s), u"Ctrl+5"_s);
    QCOMPARE(keys(u"File History window: blame"_s, u"Blame Previous Revision"_s), u"B"_s);
    // A command without a key can be given one.
    QCOMPARE(keys(u"Resolve Conflicts window"_s, u"Mark as Resolved"_s), QString());
    // This only opens a menu.
    QCOMPARE(rows().filter(u"Recent Repositories"_s), QStringList());
}

void TestShortcutEditor::changedKeyWorksAtOnceAndAfterARestart()
{
    open();
    record(u"Main window"_s, u"Show Left Panel"_s, Qt::CTRL | Qt::Key_J);
    QCOMPARE(keys(u"Main window"_s, u"Show Left Panel"_s), u"Ctrl+J"_s);
    press(QDialogButtonBox::Ok);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));

    QVERIFY(m_app->shows(u"leftPanel"_s));
    m_app->press(Qt::CTRL | Qt::ALT | Qt::Key_C);
    QVERIFY(m_app->shows(u"leftPanel"_s));
    m_app->press(Qt::CTRL | Qt::Key_J);
    QVERIFY(!m_app->shows(u"leftPanel"_s));

    m_app.reset();
    m_app = std::make_unique<AppDriver>(QStringList{m_repository->path()});
    QTRY_COMPARE(m_app->subjects().size(), 3);
    m_app->press(Qt::CTRL | Qt::Key_J);
    QVERIFY(m_app->shows(u"leftPanel"_s));
    open();
    QCOMPARE(keys(u"Main window"_s, u"Show Left Panel"_s), u"Ctrl+J"_s);
}

void TestShortcutEditor::defaultKeysDontClash()
{
    open();
    QCOMPARE(clash(), QString());
    QVERIFY(canAccept());
}

void TestShortcutEditor::namesTellCommandsApart()
{
    open();
    QStringList names = rows();
    QVERIFY(names.size() > 100);
    names.sort();
    QStringList repeated;
    for (qsizetype i = 1; i < names.size(); ++i) {
        if (names[i] == names[i - 1]) {
            repeated << names[i];
        }
    }
    QCOMPARE(repeated, QStringList());
}

void TestShortcutEditor::reportsAClashInTheSamePlace()
{
    open();
    record(u"Main window"_s, u"Show Left Panel"_s, Qt::Key_F5);
    QVERIFY2(clash().contains(u"F5"_s) && clash().contains(u"“Show Left Panel”"_s) && clash().contains(u"“Refresh”"_s), qPrintable(clash()));
    QVERIFY(!canAccept());

    record(u"Main window"_s, u"Show Left Panel"_s, Qt::Key_F6);
    QCOMPARE(clash(), QString());
    QVERIFY(canAccept());
}

void TestShortcutEditor::allowsTheSameKeyInDifferentPlaces()
{
    open();
    // Refresh has F5 in the whole window. In the grid, its own command wins.
    record(u"Commits"_s, u"Go to Parent"_s, Qt::Key_F5);
    QCOMPARE(clash(), QString());
    // The Commit window has Ctrl+S.
    record(u"Main window"_s, u"Show Left Panel"_s, Qt::CTRL | Qt::Key_S);
    QCOMPARE(clash(), QString());
    // And there, S means something else in each panel.
    record(u"File lists"_s, u"File History"_s, Qt::Key_S);
    QCOMPARE(clash(), QString());
    press(QDialogButtonBox::Ok);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));

    m_app->find(u"revisionGrid"_s)->setFocus();
    m_app->clickCommit(u"Commit 3"_s);
    m_app->press(Qt::Key_F5);
    QTRY_COMPARE(m_app->selectedSubjects(), QStringList({u"Commit 2"_s}));
}

void TestShortcutEditor::reportsAClashInAWindowThatIsClosed()
{
    open();
    // The viewer's commands are the same in the Commit window, whose diff has S for staging.
    record(u"Text and diff viewer"_s, u"Syntax Colors"_s, Qt::Key_S);
    QVERIFY2(clash().contains(u"“Stage Lines” (Commit window: diff)"_s), qPrintable(clash()));
    record(u"Text and diff viewer"_s, u"Syntax Colors"_s, Qt::Key_X);
    QCOMPARE(clash(), QString());

    // Close Window has Ctrl+W in each of these windows.
    record(u"Resolve Conflicts window"_s, u"Mark as Resolved"_s, Qt::CTRL | Qt::Key_W);
    QVERIFY2(clash().contains(u"“Close Window”"_s), qPrintable(clash()));
}

void TestShortcutEditor::keyCanBeTakenFromTheOtherCommand()
{
    open();
    record(u"Main window"_s, u"Show Left Panel"_s, Qt::Key_F5);
    auto *message = m_app->find<KMessageWidget>(u"shortcutClash"_s);
    QCOMPARE(message->actions().size(), 1);
    QCOMPARE(message->actions().first()->text(), u"Remove from “Refresh”"_s);
    message->actions().first()->trigger();
    QCOMPARE(clash(), QString());
    QCOMPARE(keys(u"Main window"_s, u"Refresh"_s), QString());
    QCOMPARE(keys(u"Main window"_s, u"Show Left Panel"_s), u"F5"_s);
    press(QDialogButtonBox::Ok);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));

    m_app->press(Qt::Key_F5);
    QVERIFY(!m_app->shows(u"leftPanel"_s));
    // No key is a choice too, which must survive a restart.
    open();
    QCOMPARE(keys(u"Main window"_s, u"Refresh"_s), QString());
}

void TestShortcutEditor::cancelChangesNothing()
{
    open();
    record(u"Main window"_s, u"Show Left Panel"_s, Qt::CTRL | Qt::Key_J);
    press(QDialogButtonBox::Cancel);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));
    m_app->press(Qt::CTRL | Qt::Key_J);
    QVERIFY(m_app->shows(u"leftPanel"_s));
    open();
    QCOMPARE(keys(u"Main window"_s, u"Show Left Panel"_s), u"Ctrl+Alt+C"_s);
}

void TestShortcutEditor::keyCanBeRemovedAndRestored()
{
    open();
    record(u"Main window"_s, u"Show Left Panel"_s, Qt::CTRL | Qt::Key_J);
    auto *useDefault = m_app->find<QPushButton>(u"useDefault"_s);
    QVERIFY(useDefault->isEnabled());
    useDefault->click();
    QCOMPARE(keys(u"Main window"_s, u"Show Left Panel"_s), u"Ctrl+Alt+C"_s);
    QVERIFY(!useDefault->isEnabled());
}

void TestShortcutEditor::restoreDefaultsAppliesToAll()
{
    open();
    record(u"Main window"_s, u"Show Left Panel"_s, Qt::CTRL | Qt::Key_J);
    record(u"Commits"_s, u"Go to Parent"_s, Qt::CTRL | Qt::Key_K);
    press(QDialogButtonBox::Ok);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));

    open();
    press(QDialogButtonBox::RestoreDefaults);
    QCOMPARE(keys(u"Main window"_s, u"Show Left Panel"_s), u"Ctrl+Alt+C"_s);
    QCOMPARE(keys(u"Commits"_s, u"Go to Parent"_s), u"Ctrl+P"_s);
    press(QDialogButtonBox::Ok);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));
    m_app->press(Qt::CTRL | Qt::ALT | Qt::Key_C);
    QVERIFY(!m_app->shows(u"leftPanel"_s));
}

void TestShortcutEditor::changesReachAnOpenWindow()
{
    m_repository->write(u"new.txt"_s, "new\n");
    m_app->press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(m_app->shows(u"commitWindow"_s));
    auto *stageAll = m_app->find<QAbstractButton>(u"stageAll"_s);
    QTRY_VERIFY(stageAll->isEnabled());

    m_app->window()->activateWindow();
    QTRY_COMPARE(QApplication::activeWindow(), qobject_cast<QWidget *>(m_app->window()));
    open();
    record(u"Commit window"_s, u"Stage All"_s, Qt::CTRL | Qt::Key_J);
    press(QDialogButtonBox::Ok);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));

    m_app->find(u"commitWindow"_s)->activateWindow();
    QTRY_COMPARE(QApplication::activeWindow(), m_app->find(u"commitWindow"_s));
    m_app->press(Qt::CTRL | Qt::Key_J);
    QTRY_COMPARE(m_repository->git({u"diff"_s, u"--cached"_s, u"--name-only"_s}).trimmed(), u"new.txt"_s);
}

void TestShortcutEditor::alternativeKeyWorks()
{
    open();
    record(u"Main window"_s, u"Show Left Panel"_s, Qt::Key_F6, u"alternativeShortcut"_s);
    QCOMPARE(keys(u"Main window"_s, u"Show Left Panel"_s), u"Ctrl+Alt+C, F6"_s);
    press(QDialogButtonBox::Ok);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));
    m_app->press(Qt::Key_F6);
    QVERIFY(!m_app->shows(u"leftPanel"_s));
    m_app->press(Qt::CTRL | Qt::ALT | Qt::Key_C);
    QVERIFY(m_app->shows(u"leftPanel"_s));
}

void TestShortcutEditor::searchFindsCommandsAndKeys()
{
    open();
    auto *search = m_app->find<QLineEdit>(u"shortcutSearch"_s);
    search->setText(u"stage hunk"_s);
    QCOMPARE(rows(), QStringList({u"Commit window: diff: Stage Hunk"_s, u"Commit window: diff: Unstage Hunk"_s}));
    search->setText(u"ctrl+alt+c"_s);
    QCOMPARE(rows(), QStringList({u"Main window: Show Left Panel"_s}));
    search->setText(u"no such command"_s);
    QCOMPARE(rows(), QStringList());
    QVERIFY(!m_app->find(u"shortcut"_s)->isEnabled());
    search->clear();
    QVERIFY(rows().size() > 100);
}

void TestShortcutEditor::worksWithTheKeyboardOnly()
{
    open();
    QCOMPARE(QApplication::focusWidget(), m_app->find(u"shortcutSearch"_s));
    QTest::keyClicks(QApplication::focusWidget(), u"left panel"_s);
    m_app->press(Qt::Key_Return); // Goes to the list; it doesn't close the dialog.
    QCOMPARE(QApplication::focusWidget(), m_app->find(u"shortcutList"_s));
    auto *list = m_app->find<QTreeWidget>(u"shortcutList"_s);
    QTest::keyClicks(list, u"Show Left"_s);
    QCOMPARE(list->currentItem()->text(0), u"Show Left Panel"_s);
    m_app->press(Qt::Key_Return);
    QTest::keyClick(list->window()->windowHandle(), Qt::Key_F6);
    QCOMPARE(keys(u"Main window"_s, u"Show Left Panel"_s), u"F6"_s);
    QCOMPARE(QApplication::focusWidget(), list);
    // Enter in a button is the button's.
    m_app->find(u"settingsDialog"_s)->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->setFocus();
    m_app->press(Qt::Key_Return);
    QTRY_VERIFY(!m_app->shows(u"settingsDialog"_s));
    m_app->press(Qt::Key_F6);
    QVERIFY(!m_app->shows(u"leftPanel"_s));
}

APP_TEST_MAIN(TestShortcutEditor)
#include "test_shortcuteditor.moc"
