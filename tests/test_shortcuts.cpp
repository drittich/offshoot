#include "app/application.h"
#include "app/commandregistry.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWindow>

using namespace Qt::StringLiterals;

/**
 * Which command a key runs, depending on where the focus is.
 *
 * The commands are made up, so that this doesn't change with the application's own shortcuts.
 */
class TestShortcuts : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void cleanup();
    void focusedPanelTakesPriority();
    void panelKeyDoesNothingElsewhere();
    void innermostPanelTakesPriority();
    void disabledPanelCommandStillOwnsItsKey();
    void singleLettersAreTypedInTextFields();
    void editingKeysStayWithTextFields();
    void otherPanelKeysWorkFromTextFields();
    void singleLettersWorkInReadOnlyText();
    void shiftedSymbolsMatch();
    void keySequencesWork();
    void changedShortcutIsUsed();

private:
    QAction *add(const QString &id, const QKeySequence &keys, QWidget *panel = nullptr);
    QStringList pressIn(QWidget *widget, const QKeySequence &keys);

    std::unique_ptr<TestRepository> m_repository;
    std::unique_ptr<AppDriver> m_app;
    QWidget *m_panel = nullptr;
    QWidget *m_inner = nullptr;
    QLineEdit *m_field = nullptr;
    QPlainTextEdit *m_text = nullptr;
    QStringList m_ran;
};

void TestShortcuts::init()
{
    m_repository = std::make_unique<TestRepository>(Fixtures::linear());
    m_app = std::make_unique<AppDriver>(QStringList{m_repository->path()});
    QTRY_COMPARE(m_app->subjects().size(), 3);

    // A tab holding a text field, and an inner panel with read-only text.
    m_panel = new QWidget;
    auto *layout = new QVBoxLayout(m_panel);
    m_field = new QLineEdit;
    m_inner = new QWidget;
    m_text = new QPlainTextEdit(m_inner);
    m_text->setReadOnly(true);
    layout->addWidget(m_field);
    layout->addWidget(m_inner);
    QTabWidget *tabs = m_app->window()->detailTabs();
    tabs->addTab(m_panel, u"Test"_s);
    tabs->setCurrentWidget(m_panel);
    m_ran.clear();
}

void TestShortcuts::cleanup()
{
    m_app.reset();
}

QAction *TestShortcuts::add(const QString &id, const QKeySequence &keys, QWidget *panel)
{
    return m_app->window()->commands()->add({
        .id = id,
        .text = id,
        .icon = {},
        .shortcuts = {keys},
        .panel = panel,
        .run = [this, id] { m_ran << id; },
        .isAvailable = {},
    });
}

QStringList TestShortcuts::pressIn(QWidget *widget, const QKeySequence &keys)
{
    m_ran.clear();
    widget->setFocus();
    m_app->press(keys);
    return m_ran;
}

void TestShortcuts::focusedPanelTakesPriority()
{
    const QKeySequence keys(Qt::CTRL | Qt::Key_J);
    add(u"window"_s, keys);
    add(u"panel"_s, keys, m_panel);

    QCOMPARE(pressIn(m_text, keys), QStringList({u"panel"_s}));
    QCOMPARE(pressIn(m_app->find(u"revisionGrid"_s), keys), QStringList({u"window"_s}));

    // The same when the key arrives at the window, as it does from a real keyboard.
    m_ran.clear();
    m_text->setFocus();
    QTest::keyClick(m_app->window()->windowHandle(), Qt::Key_J, Qt::ControlModifier);
    QCOMPARE(m_ran, QStringList({u"panel"_s}));
}

void TestShortcuts::panelKeyDoesNothingElsewhere()
{
    const QKeySequence keys(Qt::Key_F7);
    add(u"panel"_s, keys, m_panel);

    QCOMPARE(pressIn(m_app->find(u"revisionGrid"_s), keys), QStringList());
    QCOMPARE(pressIn(m_text, keys), QStringList({u"panel"_s}));
}

void TestShortcuts::innermostPanelTakesPriority()
{
    const QKeySequence keys(Qt::Key_F7);
    add(u"panel"_s, keys, m_panel);
    add(u"inner"_s, keys, m_inner);

    QCOMPARE(pressIn(m_text, keys), QStringList({u"inner"_s}));
    QCOMPARE(pressIn(m_field, keys), QStringList({u"panel"_s}));
}

void TestShortcuts::disabledPanelCommandStillOwnsItsKey()
{
    const QKeySequence keys(Qt::CTRL | Qt::Key_J);
    add(u"window"_s, keys);
    add(u"panel"_s, keys, m_panel)->setEnabled(false);

    QCOMPARE(pressIn(m_text, keys), QStringList());
}

void TestShortcuts::singleLettersAreTypedInTextFields()
{
    add(u"window"_s, Qt::Key_J);
    add(u"panel"_s, Qt::Key_X, m_panel);
    add(u"shifted"_s, Qt::SHIFT | Qt::Key_S, m_panel);

    QCOMPARE(pressIn(m_field, Qt::Key_J), QStringList());
    QCOMPARE(pressIn(m_field, Qt::Key_X), QStringList());
    QCOMPARE(pressIn(m_field, Qt::SHIFT | Qt::Key_S), QStringList());
    QCOMPARE(m_field->text().toLower(), u"jxs"_s);
}

void TestShortcuts::editingKeysStayWithTextFields()
{
    add(u"panel"_s, Qt::Key_Delete, m_panel);
    m_field->setText(u"abc"_s);
    m_field->setCursorPosition(0);

    QCOMPARE(pressIn(m_field, Qt::Key_Delete), QStringList());
    QCOMPARE(m_field->text(), u"bc"_s);
    QCOMPARE(pressIn(m_text, Qt::Key_Delete), QStringList({u"panel"_s}));
}

void TestShortcuts::otherPanelKeysWorkFromTextFields()
{
    const QKeySequence keys(Qt::CTRL | Qt::Key_J);
    add(u"window"_s, keys);
    add(u"panel"_s, keys, m_panel);

    QCOMPARE(pressIn(m_field, keys), QStringList({u"panel"_s}));
}

void TestShortcuts::singleLettersWorkInReadOnlyText()
{
    add(u"panel"_s, Qt::Key_X, m_panel);

    QCOMPARE(pressIn(m_text, Qt::Key_X), QStringList({u"panel"_s}));
    m_text->setReadOnly(false);
    QCOMPARE(pressIn(m_text, Qt::Key_X), QStringList());
}

void TestShortcuts::shiftedSymbolsMatch()
{
    add(u"window"_s, Qt::CTRL | Qt::Key_Plus);
    add(u"panel"_s, Qt::CTRL | Qt::Key_Plus, m_panel);

    // On many keyboards plus needs Shift.
    QCOMPARE(pressIn(m_text, Qt::CTRL | Qt::SHIFT | Qt::Key_Plus), QStringList({u"panel"_s}));
    QCOMPARE(pressIn(m_text, QKeyCombination(Qt::ControlModifier | Qt::KeypadModifier, Qt::Key_Plus)), QStringList({u"panel"_s}));
}

void TestShortcuts::keySequencesWork()
{
    const QKeySequence keys(Qt::CTRL | Qt::Key_J, QKeyCombination(Qt::Key_K));
    add(u"panel"_s, keys, m_panel);

    QCOMPARE(pressIn(m_text, keys), QStringList({u"panel"_s}));
    QCOMPARE(pressIn(m_app->find(u"revisionGrid"_s), keys), QStringList());
}

void TestShortcuts::changedShortcutIsUsed()
{
    QAction *action = add(u"panel"_s, Qt::Key_F7, m_panel);
    action->setShortcut(Qt::Key_F8);

    QCOMPARE(pressIn(m_text, Qt::Key_F7), QStringList());
    QCOMPARE(pressIn(m_text, Qt::Key_F8), QStringList({u"panel"_s}));
}

APP_TEST_MAIN(TestShortcuts)
#include "test_shortcuts.moc"
