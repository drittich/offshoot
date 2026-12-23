#include "app/application.h"
#include "app/commandregistry.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QRadioButton>
#include <QScopeGuard>
#include <QTabWidget>
#include <QTreeView>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
/// Something of everything: merged and unmerged branches, a remote, a tag, a stash, a second worktree and uncommitted work.
TestRepository everything()
{
    TestRepository repository = Fixtures::merged();
    const QString remote = newTemporaryDirectory() + u"/remote.git"_s;
    repository.git({u"init"_s, u"--quiet"_s, u"--bare"_s, remote});
    repository.git({u"remote"_s, u"add"_s, u"origin"_s, remote});
    repository.git({u"push"_s, u"--quiet"_s, u"--set-upstream"_s, u"origin"_s, u"main"_s, u"feature:shared"_s});
    repository.git({u"tag"_s, u"v1"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"topic"_s, u"HEAD~1"_s});
    repository.commit(u"Topic work"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"Base.txt"_s, "stashed\n");
    repository.git({u"stash"_s, u"push"_s, u"--quiet"_s, u"--message"_s, u"Set aside"_s});
    const QString linked = newTemporaryDirectory() + u"/linked"_s;
    repository.git({u"worktree"_s, u"add"_s, u"--quiet"_s, u"-b"_s, u"side"_s, linked});
    TestRepository::at(linked).write(u"lost.txt"_s, "lost\n");
    repository.write(u"Base.txt"_s, "changed\n");
    return repository;
}

QString describe(const QWidget *widget)
{
    if (!widget) {
        return u"nothing"_s;
    }
    const QString text = widget->property("text").toString();
    return QString::fromLatin1(widget->metaObject()->className()) + u" "_s + (widget->objectName().isEmpty() ? text : widget->objectName());
}

/// The controls that a user can do something with.
QList<QWidget *> controls(const QWidget *dialog)
{
    QList<QWidget *> controls;
    const QList<QWidget *> widgets = dialog->findChildren<QWidget *>();
    for (QWidget *widget : widgets) {
        const bool isControl = qobject_cast<QAbstractButton *>(widget) || qobject_cast<QLineEdit *>(widget) || qobject_cast<QComboBox *>(widget)
            || qobject_cast<QAbstractItemView *>(widget) || qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QPlainTextEdit *>(widget);
        const QWidget *parent = widget->parentWidget();
        // Such as a combo box's text field and a text field's button to clear it.
        const bool isPart = qobject_cast<const QLineEdit *>(parent) || qobject_cast<const QComboBox *>(parent) || qobject_cast<const QAbstractSpinBox *>(parent)
            || widget->inherits("QHeaderView") || widget->window() != dialog;
        const auto *radio = qobject_cast<QRadioButton *>(widget);
        const bool isOtherChoice = radio && !radio->isChecked(); // The arrow keys go there.
        if (isControl && !isPart && !isOtherChoice && widget->isVisible() && widget->isEnabled()) {
            controls << widget;
        }
    }
    return controls;
}

/// The letter after "&", or null.
QChar mnemonic(const QString &text)
{
    for (qsizetype i = 0; i + 1 < text.size(); ++i) {
        if (text[i] == u'&' && text[++i] != u'&') {
            return text[i].toLower();
        }
    }
    return {};
}

/// The letters that several texts use, with those texts.
QStringList sharedMnemonics(const QStringList &texts)
{
    QMap<QChar, QStringList> users;
    for (const QString &text : texts) {
        if (const QChar letter = mnemonic(text); !letter.isNull()) {
            users[letter] << text;
        }
    }
    QStringList shared;
    for (const auto &[letter, users] : users.asKeyValueRange()) {
        if (users.size() > 1) {
            shared << users.join(u" / "_s);
        }
    }
    return shared;
}
}

/// Whether the dialogs and menus can be used without a mouse, and with a large font.
class TestDialogKeys : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void cleanup();
    void everyControlCanBeReached_data();
    void everyControlCanBeReached();
    void largeTextFits_data();
    void largeTextFits();
    void menuLettersAreUnique();
    void contextMenusOpenWithTheKeyboard();

private:
    /// Opens the dialog of the current row of test data.
    QWidget *openDialog();

    std::unique_ptr<TestRepository> m_repository;
    std::unique_ptr<AppDriver> m_app;
};

void TestDialogKeys::init()
{
    m_repository = std::make_unique<TestRepository>(everything());
    m_app = std::make_unique<AppDriver>(QStringList{m_repository->path()});
    QTRY_VERIFY(m_app->subjects().size() >= 5);
}

void TestDialogKeys::cleanup()
{
    m_app.reset();
}

void TestDialogKeys::everyControlCanBeReached_data()
{
    QTest::addColumn<QString>("commit");
    QTest::addColumn<QString>("ref");
    QTest::addColumn<QString>("command");
    QTest::addColumn<QString>("dialog");
    QTest::addColumn<QString>("initialFocus");

    const QString none;
    QTest::newRow("settings") << none << none << u"application.settings"_s << u"settingsDialog"_s << u"shortcutSearch"_s;
    QTest::newRow("go to commit") << none << none << u"navigate.goToCommit"_s << u"goToCommitDialog"_s << u"goToCommitText"_s;
    QTest::newRow("filter") << none << none << u"grid.filter"_s << u"filterDialog"_s << u"filterMessage"_s;
    QTest::newRow("check out") << none << none << u"branch.checkOut"_s << u"checkoutDialog"_s << u"branchSearch"_s;
    QTest::newRow("local changes") << none << u"topic"_s << u"ref.checkOut"_s << u"localChangesDialog"_s << u"keepChanges"_s;
    QTest::newRow("remote branch") << none << u"shared"_s << u"ref.checkOut"_s << u"remoteBranchDialog"_s << u"refName"_s;
    QTest::newRow("create branch") << u"Main work"_s << none << u"branch.create"_s << u"createBranchDialog"_s << u"refName"_s;
    QTest::newRow("create tag") << u"Main work"_s << none << u"tag.create"_s << u"createTagDialog"_s << u"refName"_s;
    QTest::newRow("rename branch") << none << u"topic"_s << u"ref.rename"_s << u"renameBranchDialog"_s << u"refName"_s;
    QTest::newRow("delete branch") << none << u"topic"_s << u"ref.delete"_s << u"confirmation"_s << none;
    QTest::newRow("merge") << none << none << u"branch.merge"_s << u"mergeDialog"_s << u"mergeSource"_s;
    QTest::newRow("rebase") << u"Topic work"_s << none << u"commit.rebase"_s << u"rebaseDialog"_s << none;
    QTest::newRow("reset") << u"Main work"_s << none << u"commit.reset"_s << u"resetDialog"_s << u"mixedReset"_s;
    QTest::newRow("mainline") << u"Merge feature"_s << none << u"commit.revert"_s << u"mainlineDialog"_s << u"mainlineParents"_s;
    QTest::newRow("pull") << none << none << u"remote.pull"_s << u"pullDialog"_s << none;
    QTest::newRow("push") << none << none << u"remote.push"_s << u"pushDialog"_s << none;
    QTest::newRow("fetch") << none << none << u"remote.fetch"_s << u"fetchDialog"_s << u"fetchRemote"_s;
    QTest::newRow("transfer") << none << none << u"remote.quickFetch"_s << u"transferDialog"_s << u"transferCancel"_s;
    QTest::newRow("failure") << none << none << u"remote.quickFetch"_s << u"failureDialog"_s << none;
    QTest::newRow("remotes") << none << none << u"remote.manage"_s << u"remotesDialog"_s << u"remotesList"_s;
    QTest::newRow("add remote") << none << none << u"remote.manage"_s << u"remoteDialog"_s << u"remoteName"_s;
    QTest::newRow("filter by branch") << none << none << u"grid.matchingBranches"_s << u"branchFilterDialog"_s << none;
    QTest::newRow("detached") << u"Main work"_s << none << u"commit.checkOut"_s << u"detachedDialog"_s << none;
    QTest::newRow("stash") << none << none << u"stash.create"_s << u"stashDialog"_s << u"stashMessage"_s;
    QTest::newRow("create worktree") << u"Main work"_s << none << u"commit.createWorktree"_s << u"createWorktreeDialog"_s << u"branchName"_s;
    QTest::newRow("remove worktree") << none << u"linked: side"_s << u"worktree.remove"_s << u"confirmation"_s << none;
}

QWidget *TestDialogKeys::openDialog()
{
    QFETCH(const QString, commit);
    QFETCH(const QString, ref);
    QFETCH(const QString, command);
    QFETCH(const QString, dialog);
    if (dialog == u"transferDialog") {
        // A connection that never answers.
        m_repository->git({u"remote"_s, u"set-url"_s, u"origin"_s, u"ssh://host.invalid/remote.git"_s});
        m_repository->git({u"config"_s, u"ssh.variant"_s, u"simple"_s});
        m_repository->git({u"config"_s, u"core.sshCommand"_s, u"sh -c 'exec sleep 60'"_s});
    } else if (dialog == u"failureDialog") {
        m_repository->git({u"remote"_s, u"set-url"_s, u"origin"_s, newTemporaryDirectory() + u"/missing.git"_s});
    }
    QAction *action = m_app->window()->commands()->action(command);
    if (!commit.isEmpty()) {
        m_app->clickCommit(commit);
    }
    if (!ref.isEmpty()) {
        auto *tree = m_app->find<QTreeView>(u"refsTree"_s);
        const auto isListed = [tree, &ref] {
            return !tree->model()->match(tree->model()->index(0, 0), Qt::DisplayRole, ref, 1, Qt::MatchExactly | Qt::MatchRecursive).isEmpty();
        };
        if (!QTest::qWaitFor(isListed)) {
            return nullptr;
        }
        tree->expandAll();
        m_app->clickRef(ref);
    }
    if (!QTest::qWaitFor([action] {
            return action->isEnabled();
        })) {
        return nullptr;
    }
    action->trigger();
    if (dialog == u"remoteDialog") {
        // It opens from another dialog.
        if (!QTest::qWaitFor([this] {
                return m_app->shows(u"remotesDialog"_s);
            })) {
            return nullptr;
        }
        QTest::keyClick(m_app->find(u"addRemote"_s), Qt::Key_Space);
    }
    const bool isOpen = QTest::qWaitFor([this, &dialog] {
        return m_app->shows(dialog) && QApplication::activeWindow() == m_app->find(dialog);
    });
    return isOpen ? m_app->find(dialog) : nullptr;
}

void TestDialogKeys::everyControlCanBeReached()
{
    QFETCH(const QString, dialog);
    QFETCH(const QString, initialFocus);
    QWidget *window = openDialog();
    QVERIFY(window);

    QWidget *first = QApplication::focusWidget();
    QVERIFY(first && window->isAncestorOf(first));
    if (!initialFocus.isEmpty()) {
        QCOMPARE(describe(first).section(u' ', 1), initialFocus);
    }

    // Tab goes through everything and comes back.
    QList<QWidget *> reached{first};
    for (int i = 0; i < 40; ++i) {
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        if (QApplication::focusWidget() == first) {
            break;
        }
        reached << QApplication::focusWidget();
    }
    QCOMPARE(QApplication::focusWidget(), first);
    QStringList order;
    std::ranges::transform(reached, std::back_inserter(order), describe);
    QStringList missed;
    const QList<QWidget *> all = controls(window);
    for (const QWidget *control : all) {
        const bool isReached = std::ranges::any_of(reached, [control](const QWidget *widget) {
            return widget == control || control->isAncestorOf(widget) || control->focusProxy() == widget;
        });
        if (!isReached) {
            missed << describe(control);
        }
    }
    QVERIFY2(missed.isEmpty(), qPrintable(u"Tab doesn't reach "_s + missed.join(u", "_s) + u". It goes to "_s + order.join(u", "_s)));

    // From top to bottom, starting anywhere.
    QStringList jumps;
    for (qsizetype i = 1; i < reached.size(); ++i) {
        const auto place = [window](const QWidget *widget) {
            return QRect(widget->mapTo(window, QPoint()), widget->size());
        };
        if (place(reached[i]).bottom() < place(reached[i - 1]).top()) {
            jumps << describe(reached[i - 1]) + u" to "_s + describe(reached[i]);
        }
    }
    QVERIFY2(jumps.size() <= 1, qPrintable(u"The focus jumps back from "_s + jumps.join(u", "_s)));

    QStringList texts;
    for (const QWidget *widget : window->findChildren<QWidget *>()) {
        if (widget->isVisible() && (qobject_cast<const QAbstractButton *>(widget) || qobject_cast<const QLabel *>(widget))) {
            texts << widget->property("text").toString();
        }
    }
    QCOMPARE(sharedMnemonics(texts).join(u"; "_s), QString());

    m_app->press(Qt::Key_Escape);
    QTRY_VERIFY(!m_app->shows(dialog));
}

void TestDialogKeys::largeTextFits_data()
{
    everyControlCanBeReached_data();
}

void TestDialogKeys::largeTextFits()
{
    const QFont usual = QApplication::font();
    const auto restore = qScopeGuard([&usual] {
        QApplication::setFont(usual);
    });
    QFont large = usual;
    large.setPointSizeF(usual.pointSizeF() * 1.6);
    QApplication::setFont(large);
    QWidget *window = openDialog();
    QVERIFY(window);
    QCoreApplication::sendPostedEvents(); // Those for the final layout, and those that they post.

    QStringList problems;
    const QList<QWidget *> widgets = window->findChildren<QWidget *>();
    for (const QWidget *widget : widgets) {
        const QWidget *parent = widget->parentWidget();
        if (!widget->isVisible() || widget->window() != window || !parent->layout() || parent->layout()->indexOf(widget) < 0) {
            continue;
        }
        if (const auto *label = qobject_cast<const QLabel *>(widget); label && label->wordWrap() && label->height() < label->heightForWidth(label->width())) {
            problems << u"cut off: "_s + label->text();
        }
        const QList<QWidget *> siblings = parent->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
        for (const QWidget *sibling : siblings) {
            if (sibling > widget && sibling->isVisible() && parent->layout()->indexOf(sibling) >= 0 && sibling->geometry().intersects(widget->geometry())) {
                problems << describe(widget) + u" overlaps "_s + describe(sibling);
            }
        }
    }
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u"\n"_s)));
}

void TestDialogKeys::menuLettersAreUnique()
{
    QStringList shared;
    const auto check = [&shared](const QWidget *menu) {
        QStringList texts;
        const QList<QAction *> actions = menu->actions();
        for (const QAction *action : actions) {
            if (action->isVisible()) {
                texts << action->text();
            }
        }
        shared << sharedMnemonics(texts);
    };
    check(m_app->window()->menuBar());
    const QList<QMenu *> menus = m_app->window()->findChildren<QMenu *>();
    QVERIFY(menus.size() > 5);
    for (const QMenu *menu : menus) {
        check(menu);
    }
    QVERIFY2(shared.isEmpty(), qPrintable(shared.join(u"\n"_s)));
}

void TestDialogKeys::contextMenusOpenWithTheKeyboard()
{
    const auto openMenu = [this](const QString &widget, const QString &menu) {
        QWidget *target = m_app->find(widget);
        QVERIFY2(target, qPrintable(widget));
        // Offscreen there is no window manager to do this when a menu closes.
        m_app->window()->activateWindow();
        QTRY_COMPARE(QApplication::activeWindow(), qobject_cast<QWidget *>(m_app->window()));
        target->setFocus();
        // The platform normally turns the Menu key into this.
        QContextMenuEvent event(QContextMenuEvent::Keyboard, target->rect().center(), target->mapToGlobal(target->rect().center()));
        QApplication::sendEvent(QApplication::focusWidget(), &event);
        QVERIFY2(m_app->shows(menu), qPrintable(menu));
        QTest::keyClick(m_app->find(menu), Qt::Key_Escape);
        QTRY_VERIFY(!m_app->shows(menu));
    };
    m_app->clickCommit(u"Main work"_s);
    openMenu(u"revisionGrid"_s, u"commitMenu"_s);
    m_app->window()->showDetailTab(m_app->window()->detailTabs()->widget(1));
    QTRY_VERIFY(m_app->shows(u"diffText"_s));
    openMenu(u"fileList"_s, u"changedFileMenu"_s);
    openMenu(u"diffText"_s, u"viewerMenu"_s);
    m_app->window()->showDetailTab(m_app->window()->detailTabs()->widget(2));
    auto *tree = m_app->find<QTreeView>(u"fileTree"_s);
    QTRY_VERIFY(tree->model()->rowCount() > 0);
    tree->setCurrentIndex(tree->model()->index(0, 0));
    openMenu(u"fileTree"_s, u"treeFileMenu"_s);
    m_app->clickRef(u"topic"_s);
    openMenu(u"refsTree"_s, u"refMenu"_s);
    m_app->clickRef(u"linked: side"_s);
    openMenu(u"refsTree"_s, u"worktreeMenu"_s);
}

APP_TEST_MAIN(TestDialogKeys)
#include "test_dialogkeys.moc"
