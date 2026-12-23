#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAbstractButton>
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSplitter>
#include <QSplitterHandle>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextLayout>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <algorithm>
#include <cmath>
#include <fstream>

using namespace Qt::StringLiterals;

namespace
{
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

/// The lines of the diff shown, each after its description for a screen reader.
QStringList diffLines(const AppDriver &app)
{
    auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    QStringList lines;
    for (QTextBlock block = view ? view->document()->begin() : QTextBlock(); block.isValid(); block = block.next()) {
        view->setTextCursor(QTextCursor(block));
        lines << view->accessibleDescription() + u"| "_s + block.text();
    }
    return lines;
}

QStringList changedLines(const AppDriver &app)
{
    return diffLines(app).filter(QRegularExpression(u"^(added|removed)"_s));
}

/// The colour behind the end of the line with this text.
QColor lineColor(const AppDriver &app, const QString &text)
{
    auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    const QTextCursor cursor = view->document()->find(text);
    const QImage image = view->viewport()->grab().toImage();
    return image.pixelColor(image.width() - 5, view->cursorRect(cursor).center().y());
}

QString notice(const AppDriver &app)
{
    const auto *label = app.find<QLabel>(u"diffNotice"_s);
    return label ? label->text() : QString();
}

/// Clicks a file in the list, by part of what a screen reader says for it.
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

/// Opens a repository at its latest commit's changes.
void openDiff(const AppDriver &app)
{
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(!files(app).isEmpty());
}

QString heading(const TestRepository &repository, const QString &revision, const QString &subject)
{
    return u"Diff with: %1 %2"_s.arg(repository.git({u"rev-parse"_s, u"--short"_s, revision}), subject);
}
}

class TestDiff : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void commitIsComparedWithItsFirstParent();
    void rootCommitIsComparedWithNothing();
    void mergeGroupsFilesByParent();
    void commitWithoutChangesSaysSo();
    void listFollowsTheSelection();
    void filesCanBeFiltered();
    void headingsArePassedOver();
    void diffHasBothLineNumbers();
    void additionsAndRemovalsAreColoured();
    void lineEndingsAreShown();
    void userSettingsDoNotChangeTheDiff();
    void sameFileStaysSelected();
    void specialChangesAreDescribed_data();
    void specialChangesAreDescribed();
    void submoduleIsDescribed();
    void largeDiffIsLoadedOnRequest();
    void unusualPathsWork_data();
    void unusualPathsWork();
    void folderReplacingFileShowsOnlyTheFile();
    void tabsCanBeReachedWithKeys();
    void listWidthIsRemembered();
    void changedCodeIsLegible_data();
    void changedCodeIsLegible();
};

void TestDiff::commitIsComparedWithItsFirstParent()
{
    TestRepository repository;
    repository.write(u"changed"_s, "before\n");
    repository.write(u"gone"_s, "to be deleted\n");
    repository.write(u"old name"_s, "a file\nthat is\nto be renamed\n");
    repository.commit(u"First"_s);
    repository.write(u"changed"_s, "after\n");
    repository.write(u"folder/new"_s, "added\n");
    repository.git({u"rm"_s, u"--quiet"_s, u"gone"_s});
    repository.git({u"mv"_s, u"old name"_s, u"new name"_s});
    repository.commit(u"Second"_s);

    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);
    app.press(Qt::CTRL | Qt::Key_3);

    const QStringList expected{
        heading(repository, u"HEAD~1"_s, u"First"_s),
        u"  Second.txt, added"_s,
        u"  changed, modified"_s,
        u"  folder/new, added"_s,
        u"  gone, deleted"_s,
        u"  old name → new name, renamed"_s,
    };
    QTRY_COMPARE(files(app), expected);
}

void TestDiff::rootCommitIsComparedWithNothing()
{
    TestRepository repository;
    repository.write(u"a"_s, "1\n");
    repository.commit(u"First"_s);

    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1);
    app.press(Qt::CTRL | Qt::Key_3);

    QTRY_COMPARE(files(app), QStringList({u"Diff with: empty tree"_s, u"  First.txt, added"_s, u"  a, added"_s}));
}

void TestDiff::mergeGroupsFilesByParent()
{
    const TestRepository repository = Fixtures::merged();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);
    app.press(Qt::CTRL | Qt::Key_3);

    const QStringList expected{
        heading(repository, u"HEAD^1"_s, u"Main work"_s),
        u"  Feature work.txt, added"_s,
        heading(repository, u"HEAD^2"_s, u"Feature work"_s),
        u"  Main work.txt, added"_s,
    };
    QTRY_COMPARE(files(app), expected);
}

void TestDiff::commitWithoutChangesSaysSo()
{
    TestRepository repository = Fixtures::linear(1);
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message"_s, u"Nothing"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);
    app.press(Qt::CTRL | Qt::Key_3);

    QTRY_COMPARE(files(app), QStringList({heading(repository, u"HEAD~1"_s, u"Commit 1"_s), u"  No changes"_s}));
}

void TestDiff::listFollowsTheSelection()
{
    const TestRepository repository = Fixtures::linear(20);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 20);
    app.press(Qt::CTRL | Qt::Key_3);
    app.press(Qt::CTRL | Qt::Key_1);

    // Faster than Git can answer, so most of the reads are superseded.
    for (int i = 0; i < 10; ++i) {
        app.press(Qt::Key_Down);
        const QStringList shown = files(app);
        QVERIFY2(shown.isEmpty() || shown.last() == u"  %1.txt, added"_s.arg(app.selectedSubjects().value(0)), qPrintable(shown.join(u'\n')));
    }
    QTRY_COMPARE(files(app), QStringList({heading(repository, u"HEAD~11"_s, u"Commit 9"_s), u"  Commit 10.txt, added"_s}));
}

void TestDiff::filesCanBeFiltered()
{
    TestRepository repository;
    repository.write(u"src/Main.cpp"_s, "1\n");
    repository.write(u"src/other.cpp"_s, "2\n");
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 1);
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_COMPARE(files(app).size(), 4);

    auto *filter = app.find<QLineEdit>(u"fileFilter"_s);
    QVERIFY(filter);
    QTest::mouseClick(filter, Qt::LeftButton);
    QTest::keyClicks(filter, u"main"_s);
    QCOMPARE(files(app), QStringList({u"Diff with: empty tree"_s, u"  src/Main.cpp, added"_s}));

    QTest::keyClicks(filter, u"x"_s);
    QCOMPARE(files(app), QStringList({u"No files match the filter"_s}));

    filter->clear();
    QCOMPARE(files(app).size(), 4);
}

void TestDiff::headingsArePassedOver()
{
    const TestRepository repository = Fixtures::merged();
    AppDriver app({repository.path()});
    openDiff(app);
    const QString first = u"added, new line 1| +Feature work"_s;
    const QString second = u"added, new line 1| +Main work"_s;
    QTRY_COMPARE(changedLines(app), QStringList(first));

    app.press(Qt::Key_Down);
    QTRY_COMPARE(changedLines(app), QStringList(second));
    app.press(Qt::Key_Up);
    QTRY_COMPARE(changedLines(app), QStringList(first));
    app.press(Qt::Key_Up);
    QCOMPARE(changedLines(app), QStringList(first));

    auto *list = app.find<QTreeWidget>(u"fileList"_s);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->topLevelItem(1)).center());
    QCOMPARE(changedLines(app), QStringList(first));
    QCOMPARE(list->selectedItems().size(), 1);
}

void TestDiff::diffHasBothLineNumbers()
{
    TestRepository repository;
    repository.write(u"file"_s, "one\ntwo\nthree\n\nfive\n");
    repository.commit(u"First"_s);
    repository.write(u"file"_s, "one\n-- 2\nand a half\nthree\n\nfive");
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openDiff(app);

    chooseFile(app, u"file"_s);

    QTRY_VERIFY(diffLines(app).size() > 5);
    const QStringList lines = diffLines(app);
    QCOMPARE(lines.first(), u"| diff --git a/file b/file"_s);
    const QStringList expected{
        u"| @@ -1,5 +1,6 @@"_s,
        u"old line 1, new line 1|  one"_s,
        u"removed, old line 2| -two"_s,
        u"added, new line 2| +-- 2"_s,
        u"added, new line 3| +and a half"_s,
        u"old line 3, new line 4|  three"_s,
        u"old line 4, new line 5|  "_s,
        u"removed, old line 5| -five"_s,
        u"added, new line 6| +five"_s,
        u"| \\ No newline at end of file"_s,
    };
    QCOMPARE(lines.last(expected.size()), expected);
}

void TestDiff::additionsAndRemovalsAreColoured()
{
    TestRepository repository;
    repository.write(u"file"_s, "same\nold\n");
    repository.commit(u"First"_s);
    repository.write(u"file"_s, "same\nnew\n");
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openDiff(app);
    chooseFile(app, u"file"_s);
    QTRY_COMPARE(changedLines(app).size(), 2);

    const QColor added = lineColor(app, u"+new"_s);
    const QColor removed = lineColor(app, u"-old"_s);
    const QColor same = lineColor(app, u" same"_s);
    QVERIFY(added.green() > added.red() + 10);
    QVERIFY(removed.red() > removed.green() + 10);
    QCOMPARE(same.red(), same.green());
}

void TestDiff::lineEndingsAreShown()
{
    TestRepository repository;
    repository.write(u"all"_s, "one\r\ntwo\r\n");
    repository.write(u"some"_s, "one\r\ntwo\r\n");
    repository.commit(u"First"_s);
    repository.write(u"all"_s, "one\r\n2\r\n");
    repository.write(u"some"_s, "one\ntwo\r\n");
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openDiff(app);

    // Marks would only be in the way where every line ends the same.
    chooseFile(app, u"all"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"removed, old line 2| -two"_s, u"added, new line 2| +2"_s}));

    chooseFile(app, u"some"_s);
    QTRY_COMPARE(changedLines(app), QStringList({u"removed, old line 1| -one␍"_s, u"added, new line 1| +one"_s}));
}

void TestDiff::userSettingsDoNotChangeTheDiff()
{
    TestRepository repository;
    repository.write(u"file"_s, "one\n\ntwo\n");
    repository.commit(u"First"_s);
    repository.write(u"file"_s, "one\n\n2\n");
    repository.commit(u"Second"_s);
    for (const QString &setting : {u"diff.suppressBlankEmpty=true"_s, u"diff.noprefix=true"_s, u"color.ui=always"_s, u"diff.external=false"_s}) {
        repository.git({u"config"_s, setting.section(u'=', 0, 0), setting.section(u'=', 1)});
    }
    AppDriver app({repository.path()});
    openDiff(app);

    chooseFile(app, u"file"_s);

    QTRY_COMPARE(diffLines(app).size(), 9);
    QCOMPARE(diffLines(app).first(), u"| diff --git a/file b/file"_s);
    QCOMPARE(diffLines(app)[6], u"old line 2, new line 2|  "_s);
}

void TestDiff::sameFileStaysSelected()
{
    TestRepository repository;
    repository.write(u"shared"_s, "1\n");
    repository.commit(u"First"_s);
    repository.write(u"shared"_s, "2\n");
    repository.commit(u"Second"_s);
    repository.write(u"shared"_s, "3\n");
    repository.commit(u"Third"_s);
    AppDriver app({repository.path()});
    openDiff(app);
    chooseFile(app, u"shared"_s);
    QTRY_COMPARE(changedLines(app).size(), 2);

    app.clickCommit(u"Second"_s);

    QTRY_COMPARE(changedLines(app), QStringList({u"removed, old line 1| -1"_s, u"added, new line 1| +2"_s}));
}

void TestDiff::specialChangesAreDescribed_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("description");
    QTest::newRow("binary added") << u"bin-new, added"_s << u"This binary file was added."_s;
    QTest::newRow("binary changed") << u"bin-changed, modified"_s << u"This binary file was changed."_s;
    QTest::newRow("binary deleted") << u"bin-gone, deleted"_s << u"This binary file was deleted."_s;
    QTest::newRow("mode") << u"script, modified"_s << u"The file mode changed from 100644 to 100755 (now executable)."_s;
    QTest::newRow("renamed") << u"new-name, renamed"_s << u"The file was renamed from old-name. Its contents are the same."_s;
    QTest::newRow("empty added") << u"empty, added"_s << u"An empty file was added."_s;
}

void TestDiff::specialChangesAreDescribed()
{
    QFETCH(const QString, file);
    QFETCH(const QString, description);
    const QByteArray binary("\0\1\2", 3);
    TestRepository repository;
    repository.write(u"bin-changed"_s, binary);
    repository.write(u"bin-gone"_s, binary + "gone");
    repository.write(u"script"_s, "echo\n");
    repository.write(u"old-name"_s, "same\n");
    repository.commit(u"First"_s);
    repository.write(u"bin-changed"_s, binary + "changed");
    repository.write(u"bin-new"_s, binary + "something else entirely");
    repository.write(u"empty"_s, {});
    QFile::remove(repository.path(u"bin-gone"_s));
    repository.git({u"mv"_s, u"old-name"_s, u"new-name"_s});
    QFile::setPermissions(repository.path(u"script"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openDiff(app);

    chooseFile(app, file);

    QTRY_COMPARE(notice(app), description);
    QVERIFY(!app.shows(u"diffText"_s));
}

void TestDiff::submoduleIsDescribed()
{
    const QString first(40, u'1');
    const QString second(40, u'2');
    TestRepository repository;
    const auto setSubmodule = [&](const QString &commit) {
        repository.git({u"update-index"_s, u"--add"_s, u"--cacheinfo"_s, u"160000,%1,library"_s.arg(commit)});
        repository.git({u"commit"_s, u"--quiet"_s, u"--message"_s, commit.first(1)});
    };
    setSubmodule(first);
    setSubmodule(second);
    AppDriver app({repository.path()});
    openDiff(app);
    QTRY_COMPARE(notice(app), u"The submodule changed from commit %1 to %2."_s.arg(first, second));

    app.clickCommit(u"1"_s);

    QTRY_COMPARE(notice(app), u"A submodule was added at commit %1."_s.arg(first));
}

void TestDiff::largeDiffIsLoadedOnRequest()
{
    TestRepository repository;
    repository.write(u"data"_s, "start\n");
    repository.write(u"other"_s, "1\n");
    repository.commit(u"First"_s);
    repository.write(u"data"_s, QByteArray("a line of generated text\n").repeated(60000));
    repository.write(u"other"_s, "2\n");
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openDiff(app);

    chooseFile(app, u"data"_s);

    // Some versions of KDE's libraries group the digits.
    QTRY_COMPARE(notice(app).remove(u','), u"This diff is large so it is not shown automatically. Lines added: 60000. Lines removed: 1."_s);
    QVERIFY(!app.shows(u"diffText"_s));
    auto *load = app.find<QAbstractButton>(u"loadDiff"_s);
    QVERIFY(load);
    QTest::mouseClick(load, Qt::LeftButton);
    QTRY_VERIFY(app.shows(u"diffText"_s));
    QVERIFY(app.find<QPlainTextEdit>(u"diffText"_s)->blockCount() > 60000);

    chooseFile(app, u"other"_s);
    QTRY_COMPARE(changedLines(app).size(), 2);
    chooseFile(app, u"data"_s);
    QTRY_VERIFY(app.shows(u"loadDiff"_s));
}

void TestDiff::unusualPathsWork_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<QString>("shown");
    QTest::newRow("spaces") << QByteArray(" two  words ") << u" two  words "_s;
    QTest::newRow("newline") << QByteArray("two\nlines") << u"two\\nlines"_s;
    QTest::newRow("invalid UTF-8") << QByteArray("caf\xe9 \xe9") << u"caf\\xe9 \\xe9"_s;
    QTest::newRow("UTF-8") << QByteArray("caf\xc3\xa9 \xf0\x9f\x98\x80") << u"café 😀"_s;
    QTest::newRow("wildcard") << QByteArray("*") << u"*"_s;
    QTest::newRow("pathspec magic") << QByteArray(":(exclude)x") << u":(exclude)x"_s;
    QTest::newRow("option") << QByteArray("--stat") << u"--stat"_s;
    QTest::newRow("quotes") << QByteArray("\"a\"\\") << u"\"a\"\\"_s;
}

void TestDiff::unusualPathsWork()
{
    QFETCH(const QByteArray, path);
    QFETCH(const QString, shown);
    TestRepository repository;
    std::ofstream(repository.path().toStdString() + '/' + path.toStdString()) << "content\n";
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openDiff(app);
    QTRY_VERIFY2(files(app).contains(u"  %1, added"_s.arg(shown)), qPrintable(files(app).join(u'\n')));

    chooseFile(app, shown);

    QTRY_COMPARE(changedLines(app), QStringList(u"added, new line 1| +content"_s));
}

void TestDiff::folderReplacingFileShowsOnlyTheFile()
{
    TestRepository repository;
    repository.write(u"thing"_s, "a file\n");
    repository.commit(u"First"_s);
    QFile::remove(repository.path(u"thing"_s));
    repository.write(u"thing/inside"_s, "something quite different\n");
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openDiff(app);

    chooseFile(app, u"thing, deleted"_s);

    QTRY_COMPARE(changedLines(app), QStringList(u"removed, old line 1| -a file"_s));
}

void TestDiff::tabsCanBeReachedWithKeys()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app;
    QVERIFY(!app.menuItem(u"Navigate"_s, u"Go to Diff"_s)->isEnabled());
    app.openWithPicker(repository.path());
    QTRY_COMPARE(app.subjects().size(), 3);
    const auto *tabs = app.find<QTabWidget>(u"detailTabs"_s);
    const auto focusIn = [&app](const QString &name) {
        const QWidget *widget = app.find(name);
        return widget && (widget->hasFocus() || widget->isAncestorOf(QApplication::focusWidget()));
    };

    app.press(Qt::CTRL | Qt::Key_3);
    QVERIFY(focusIn(u"fileList"_s));

    // The next one from the last tab is the first, and the other way round.
    const int diffTab = tabs->currentIndex();
    for (int i = 1; i <= tabs->count(); ++i) {
        app.press(Qt::CTRL | Qt::Key_Tab);
        QCOMPARE(tabs->currentIndex(), (diffTab + i) % tabs->count());
        QVERIFY(tabs->currentWidget()->isAncestorOf(QApplication::focusWidget()) || tabs->currentWidget()->hasFocus());
    }
    for (int i = 1; i <= tabs->count(); ++i) {
        app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab);
        QCOMPARE(tabs->currentIndex(), (diffTab + tabs->count() - i) % tabs->count());
    }

    // The grid keeps the focus, so that the arrow keys go on moving through the commits.
    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_Tab);
    QVERIFY(tabs->currentIndex() != diffTab);
    QVERIFY(focusIn(u"revisionGrid"_s));
}

void TestDiff::listWidthIsRemembered()
{
    const TestRepository repository = Fixtures::linear();
    int width = 0;
    {
        AppDriver app({repository.path()});
        openDiff(app);
        QSplitterHandle *handle = app.find<QSplitter>(u"diffSplitter"_s)->handle(1);
        const int before = app.find(u"fileList"_s)->width();
        const QPoint start = handle->rect().center();
        QTest::mousePress(handle, Qt::LeftButton, {}, start);
        QTest::mouseMove(handle, start + QPoint(70, 0));
        QTest::mouseRelease(handle, Qt::LeftButton, {}, start);
        width = app.find(u"fileList"_s)->width();
        QCOMPARE(width, before + 70);
    }
    AppDriver app({repository.path()});
    openDiff(app);
    QTRY_COMPARE(app.find(u"fileList"_s)->width(), width);
}

void TestDiff::changedCodeIsLegible_data()
{
    QTest::addColumn<QColor>("text");
    QTest::addColumn<QColor>("base");
    QTest::newRow("Breeze Light") << QColor(0x23, 0x26, 0x29) << QColor(0xff, 0xff, 0xff);
    QTest::newRow("Breeze Dark") << QColor(0xfc, 0xfc, 0xfc) << QColor(0x14, 0x16, 0x18);
}

void TestDiff::changedCodeIsLegible()
{
    QFETCH(const QColor, text);
    QFETCH(const QColor, base);
    const QPalette usual = QApplication::palette();
    const auto restore = qScopeGuard([&usual] {
        QApplication::setPalette(usual);
    });
    QPalette palette = usual;
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::Window, base);
    QApplication::setPalette(palette);

    // Comments, preprocessor, keywords, types, strings, numbers and symbols.
    const QByteArray code = "#include <a>\n// comment\nint f(int a) { if (a < 1) return a + 1; const char *s = \"text\\n\"; }\n";
    TestRepository repository;
    repository.write(u"code.cpp"_s, code);
    repository.commit(u"Add"_s);
    repository.write(u"code.cpp"_s, QByteArray("int other;\n"));
    repository.commit(u"Remove"_s);

    // As the accessibility guidelines for web contents define it.
    const auto luminance = [](const QColor &color) {
        const auto linear = [](double value) {
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
    };
    const auto contrast = [&luminance](const QColor &one, const QColor &other) {
        const auto [darker, lighter] = std::minmax({luminance(one), luminance(other)});
        return (lighter + 0.05) / (darker + 0.05);
    };

    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 2);
    for (const QString &commit : {u"Add"_s, u"Remove"_s}) {
        app.clickCommit(commit);
        openDiff(app);
        chooseFile(app, u"code.cpp"_s);
        QTRY_VERIFY(app.shows(u"diffText"_s));
        const auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
        const QString line = (commit == u"Add" ? u"+"_s : u"-"_s) + u"// comment"_s;
        QTRY_VERIFY(view->toPlainText().contains(line));
        const QColor background = lineColor(app, line);
        QVERIFY(background != base);
        int colored = 0;
        for (QTextBlock block = view->document()->begin(); block.isValid(); block = block.next()) {
            if (!block.text().startsWith(line[0]) || block.text().startsWith(QString(3, line[0]))) {
                continue;
            }
            const QList<QTextLayout::FormatRange> formats = block.layout()->formats();
            for (const QTextLayout::FormatRange &range : formats) {
                if (range.format.hasProperty(QTextFormat::ForegroundBrush)) {
                    ++colored;
                    const QColor color = range.format.foreground().color();
                    QVERIFY2(contrast(color, background) >= 4,
                             qPrintable(u"“%1” is %2 on %3"_s.arg(block.text().mid(range.start, range.length), color.name(), background.name())));
                }
            }
        }
        QVERIFY(colored > 5);
    }
}

APP_TEST_MAIN(TestDiff)
#include "test_diff.moc"
