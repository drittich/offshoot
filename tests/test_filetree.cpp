#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <KLocalizedString>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>
#include <QTreeView>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <algorithm>
#include <filesystem>
#include <fstream>

using namespace Qt::StringLiterals;

namespace
{
QTreeView *tree(const AppDriver &app)
{
    return app.find<QTreeView>(u"fileTree"_s);
}

/// The rows of the tree that aren't in a closed folder, indented by their depth, as a screen reader gives them.
QStringList rows(const AppDriver &app)
{
    QStringList texts;
    const auto *view = tree(app);
    for (QModelIndex row = view ? view->model()->index(0, 0) : QModelIndex(); row.isValid(); row = view->indexBelow(row)) {
        QString text = row.data(Qt::AccessibleTextRole).toString();
        for (QModelIndex parent = row.parent(); parent.isValid(); parent = parent.parent()) {
            text.prepend(u"  "_s);
        }
        texts << text;
    }
    return texts;
}

/// The row with this name; the names are looked for among the rows that rows() gives.
QModelIndex findRow(const AppDriver &app, const QString &name)
{
    const auto *view = tree(app);
    QModelIndex row = view ? view->model()->index(0, 0) : QModelIndex();
    while (row.isValid() && row.data().toString() != name) {
        row = view->indexBelow(row);
    }
    return row;
}

void clickRow(const AppDriver &app, const QString &name)
{
    const QModelIndex row = findRow(app, name);
    QVERIFY2(row.isValid(), qPrintable(u"The tree doesn't show "_s + name));
    tree(app)->scrollTo(row);
    QTest::mouseClick(tree(app)->viewport(), Qt::LeftButton, {}, tree(app)->visualRect(row).center());
}

/// Opens a folder with the keyboard.
void openFolder(const AppDriver &app, const QString &name)
{
    clickRow(app, name);
    app.press(Qt::Key_Right);
}

/// The name of the selected row, if it can be seen.
QString selectedRow(const AppDriver &app)
{
    const auto *view = tree(app);
    const QModelIndex row = view ? view->selectionModel()->selectedIndexes().value(0) : QModelIndex();
    return row.isValid() && view->viewport()->rect().contains(view->visualRect(row).center()) ? row.data().toString() : QString();
}

/// The text of the file shown, or nothing if there is none.
QString text(const AppDriver &app)
{
    const auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    return view ? view->toPlainText() : QString();
}

QString labelText(const AppDriver &app, const QString &name)
{
    const auto *label = app.find<QLabel>(name);
    return label ? label->text() : QString();
}

QString notice(const AppDriver &app)
{
    return labelText(app, u"diffNotice"_s);
}

/// The files that match the search.
QStringList matches(const AppDriver &app)
{
    QStringList paths;
    const auto *view = app.find<QTreeView>(u"fileMatches"_s);
    for (int row = 0; view && row < view->model()->rowCount(); ++row) {
        paths << view->model()->index(row, 0).data().toString();
    }
    return paths;
}

/// Goes to the File tree tab, at the latest commit.
void openTree(const AppDriver &app)
{
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.press(Qt::CTRL | Qt::Key_4);
    QTRY_VERIFY(!rows(app).isEmpty());
}

QByteArray png(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    image.save(&buffer, "PNG");
    return bytes;
}
}

class TestFileTree : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void treeShowsTheCommitsFiles();
    void fileIsShownAsItWas();
    void syntaxIsColoured();
    void viewerKeysWork();
    void specialFilesAreDescribed_data();
    void specialFilesAreDescribed();
    void submoduleIsDescribed();
    void imageIsShown();
    void largeFileIsLoadedOnRequest_data();
    void largeFileIsLoadedOnRequest();
    void unusualPathsWork_data();
    void unusualPathsWork();
    void placeIsKeptBetweenCommits();
    void latestOfSeveralCommitsIsShown();
    void rapidSelectionShowsNothingStale();
    void uncommittedWorkHasNoTree();
    void commitWithoutFilesSaysSo();
    void refreshKeepsWhatIsShown();
    void otherRepositoryStartsAfresh();
    void fileIsFoundByName();
    void matchesCanBeBrowsed();
    void searchWithoutMatchesSaysSo();
    void searchFollowsTheSelection();
    void findNeedsACommit();
    void largeTreeDoesNotFreezeTheWindow();
    void unreadableFileIsReadAgainOnRefresh();
    void changedFileIsShownInTheTree();
    void missingFileIsExplained_data();
    void missingFileIsExplained();
    void showInTreeNeedsAChangedFile();
    void treeHasAContextMenu();
};

void TestFileTree::treeShowsTheCommitsFiles()
{
    TestRepository repository;
    repository.write(u"src/deep/inner.cpp"_s, "1\n");
    repository.write(u"src/main.cpp"_s, "2\n");
    repository.write(u"docs/readme"_s, "3\n");
    repository.write(u"b"_s, "4\n");
    repository.write(u"A"_s, "5\n");
    repository.commit(u"First"_s);
    repository.write(u"uncommitted"_s, "6\n");

    AppDriver app({repository.path()});
    openTree(app);
    QVERIFY(tree(app)->hasFocus());

    // Folders come first, and capitals make no difference to the order.
    QCOMPARE(rows(app), QStringList({u"docs, folder"_s, u"src, folder"_s, u"A"_s, u"b"_s, u"First.txt"_s}));
    openFolder(app, u"src"_s);
    openFolder(app, u"deep"_s);
    QCOMPARE(rows(app),
             QStringList({u"docs, folder"_s, u"src, folder"_s, u"  deep, folder"_s, u"    inner.cpp"_s, u"  main.cpp"_s, u"A"_s, u"b"_s, u"First.txt"_s}));
}

void TestFileTree::fileIsShownAsItWas()
{
    TestRepository repository;
    repository.write(u"file"_s, "old\n\ttext\n");
    repository.commit(u"First"_s);
    repository.write(u"file"_s, "new\n");
    repository.commit(u"Second"_s);
    repository.write(u"file"_s, "not committed\n");
    AppDriver app({repository.path()});
    openTree(app);

    clickRow(app, u"file"_s);
    QTRY_COMPARE(text(app), u"new"_s);

    app.clickCommit(u"First"_s);
    QTRY_COMPARE(text(app), u"old\n\ttext"_s);
    QCOMPARE(selectedRow(app), u"file"_s);
}

void TestFileTree::syntaxIsColoured()
{
    TestRepository repository;
    repository.write(u"src/main.cpp"_s, "return 1;\n");
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openTree(app);
    openFolder(app, u"src"_s);
    clickRow(app, u"main.cpp"_s);
    QTRY_COMPARE(text(app), u"return 1;"_s);

    const QTextBlock line = app.find<QPlainTextEdit>(u"diffText"_s)->document()->begin();
    QTRY_VERIFY(std::ranges::any_of(line.layout()->formats(), [](const QTextLayout::FormatRange &range) {
        return range.start == 7 && range.length == 1 && range.format.hasProperty(QTextFormat::ForegroundBrush);
    }));
}

void TestFileTree::viewerKeysWork()
{
    TestRepository repository;
    repository.write(u"file"_s, "one\ntwo\nthree\n");
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openTree(app);
    clickRow(app, u"file"_s);
    QTRY_COMPARE(text(app), u"one\ntwo\nthree"_s);
    auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, QPoint(5, 5));

    app.press(Qt::CTRL | Qt::Key_F);
    QTest::keyClicks(QApplication::focusWidget(), u"thr"_s);
    QCOMPARE(view->textCursor().selectedText(), u"thr"_s);
    app.press(Qt::Key_Escape);

    app.press(Qt::CTRL | Qt::Key_G);
    QTest::keyClicks(QApplication::focusWidget(), u"2"_s);
    app.press(Qt::Key_Return);
    QCOMPARE(view->textCursor().block().text(), u"two"_s);

    // There are no changes to move between.
    QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(5, 5), view->viewport()->mapToGlobal(QPoint(5, 5)));
    QApplication::sendEvent(view->viewport(), &event);
    QVERIFY(app.disabledEntries(u"viewerMenu"_s).contains(u"Next Change"_s));
    QVERIFY(app.disabledEntries(u"viewerMenu"_s).contains(u"Show Entire File"_s));
    QVERIFY(app.enabledEntries(u"viewerMenu"_s).contains(u"Find…"_s));
}

void TestFileTree::specialFilesAreDescribed_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("description");
    QTest::addColumn<QString>("expected");
    QTest::newRow("empty") << u"empty"_s << u"empty"_s << u"This file is empty."_s;
    QTest::newRow("binary") << u"binary"_s << u"binary"_s << u"This is a binary file."_s;
    QTest::newRow("damaged image") << u"bad.png"_s << u"bad.png"_s << u"This is a binary file."_s;
    QTest::newRow("symbolic link") << u"link"_s << u"link, symbolic link"_s << u"This is a symbolic link to some/where else."_s;
}

void TestFileTree::specialFilesAreDescribed()
{
    QFETCH(const QString, file);
    QFETCH(const QString, description);
    QFETCH(const QString, expected);
    TestRepository repository;
    repository.write(u"empty"_s, {});
    repository.write(u"binary"_s, QByteArray("a\0b", 3));
    repository.write(u"bad.png"_s, QByteArray("\0\1", 2));
    QVERIFY(QFile::link(u"some/where else"_s, repository.path(u"link"_s)));
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openTree(app);
    QVERIFY(rows(app).contains(description));

    clickRow(app, file);

    QTRY_COMPARE(notice(app), expected);
    QVERIFY(!app.shows(u"diffText"_s));
}

void TestFileTree::submoduleIsDescribed()
{
    const TestRepository library = Fixtures::linear(1);
    TestRepository repository;
    repository.git({u"clone"_s, u"--quiet"_s, library.path(), u"library"_s});
    repository.git({u"-c"_s, u"advice.addEmbeddedRepo=false"_s, u"add"_s, u"library"_s});
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openTree(app);
    QCOMPARE(rows(app), QStringList({u"First.txt"_s, u"library, submodule"_s}));

    clickRow(app, u"library"_s);

    QTRY_COMPARE(notice(app), u"This is a submodule at commit %1."_s.arg(library.id()));
}

void TestFileTree::imageIsShown()
{
    TestRepository repository;
    repository.write(u"image.png"_s, png(4, 3));
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openTree(app);

    clickRow(app, u"image.png"_s);

    QTRY_VERIFY(app.shows(u"imageAfter"_s));
    QCOMPARE(labelText(app, u"captionAfter"_s), u"4 × 3 pixels"_s);
    QVERIFY(!app.shows(u"imageBefore"_s));
    const QWidget *picture = app.find(u"imageAfter"_s);
    QCOMPARE(app.find(u"imageAfter"_s)->grab().toImage().pixelColor(picture->rect().center()), QColor(Qt::red));
}

void TestFileTree::largeFileIsLoadedOnRequest_data()
{
    QTest::addColumn<QByteArray>("contents");
    QTest::newRow("many lines") << QByteArray("a line of generated text\n").repeated(60'000);
    QTest::newRow("long line") << QByteArray(60'000, 'x');
}

void TestFileTree::largeFileIsLoadedOnRequest()
{
    QFETCH(const QByteArray, contents);
    TestRepository repository;
    repository.write(u"data"_s, contents);
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openTree(app);

    clickRow(app, u"data"_s);

    QTRY_COMPARE(notice(app), u"This file is large, so it is not shown automatically."_s);
    auto *load = app.find<QAbstractButton>(u"loadDiff"_s);
    QVERIFY(load);
    QCOMPARE(KLocalizedString::removeAcceleratorMarker(load->text()), u"Load File"_s);
    QTest::mouseClick(load, Qt::LeftButton);
    QTRY_COMPARE(text(app).size(), contents.endsWith('\n') ? contents.size() - 1 : contents.size());
}

void TestFileTree::unusualPathsWork_data()
{
    QTest::addColumn<QByteArray>("name");
    QTest::addColumn<QString>("shown");
    QTest::newRow("spaces") << QByteArray(" two  words ") << u" two  words "_s;
    QTest::newRow("newline and tab") << QByteArray("two\nlines\t") << u"two\\nlines\\t"_s;
    QTest::newRow("invalid UTF-8") << QByteArray("caf\xe9") << u"caf\\xe9"_s;
    QTest::newRow("UTF-8") << QByteArray("caf\xc3\xa9 \xf0\x9f\x98\x80") << u"café 😀"_s;
    QTest::newRow("option") << QByteArray("--stat") << u"--stat"_s;
}

void TestFileTree::unusualPathsWork()
{
    QFETCH(const QByteArray, name);
    QFETCH(const QString, shown);
    TestRepository repository;
    // The same name for the folder and the file in it.
    const std::string folder = repository.path().toStdString() + '/' + name.toStdString();
    QVERIFY(std::filesystem::create_directory(folder));
    std::ofstream(folder + '/' + name.toStdString()) << "content\n";
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openTree(app);
    QCOMPARE(rows(app).value(0), shown + u", folder"_s);

    openFolder(app, shown);
    app.press(Qt::Key_Down);

    QCOMPARE(rows(app).value(1), u"  "_s + shown);
    QTRY_COMPARE(text(app), u"content"_s);
}

void TestFileTree::placeIsKeptBetweenCommits()
{
    TestRepository repository;
    repository.write(u"src/a"_s, "1\n");
    repository.commit(u"First"_s);
    repository.write(u"src/b"_s, "2\n");
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openTree(app);
    openFolder(app, u"src"_s);
    clickRow(app, u"b"_s);
    QTRY_COMPARE(text(app), u"2"_s);

    app.clickCommit(u"First"_s);
    QTRY_COMPARE(rows(app), QStringList({u"src, folder"_s, u"  a"_s, u"First.txt"_s}));
    QTRY_COMPARE(notice(app), u"The selected commit doesn’t have “src/b”."_s);
    QCOMPARE(selectedRow(app), QString());

    app.clickCommit(u"Second"_s);
    QTRY_COMPARE(text(app), u"2"_s);
    QCOMPARE(selectedRow(app), u"b"_s);
}

void TestFileTree::latestOfSeveralCommitsIsShown()
{
    const TestRepository repository = Fixtures::linear(3);
    AppDriver app({repository.path()});
    openTree(app);
    QCOMPARE(rows(app).size(), 3);

    app.clickCommit(u"Commit 1"_s, Qt::ControlModifier);
    QCOMPARE(app.selectedSubjects().size(), 2);
    QTRY_COMPARE(rows(app), QStringList(u"Commit 1.txt"_s));

    app.clickCommit(u"Commit 2"_s, Qt::ControlModifier);
    QCOMPARE(app.selectedSubjects().size(), 3);
    QTRY_COMPARE(rows(app).size(), 2);
}

void TestFileTree::rapidSelectionShowsNothingStale()
{
    const TestRepository repository = Fixtures::linear(20);
    AppDriver app({repository.path()});
    openTree(app);
    app.press(Qt::CTRL | Qt::Key_1);

    // Faster than Git can answer, so most of the reads are superseded. Commit n has n files.
    for (int i = 1; i <= 10; ++i) {
        app.press(Qt::Key_Down);
        const qsizetype shown = rows(app).size();
        QVERIFY2(shown == 0 || shown == 20 - i, qPrintable(QString::number(shown)));
    }
    QTRY_COMPARE(rows(app).size(), 10);
}

void TestFileTree::uncommittedWorkHasNoTree()
{
    const TestRepository repository = Fixtures::linear(1);
    AppDriver app({repository.path()});
    openTree(app);
    clickRow(app, u"Commit 1.txt"_s);
    QTRY_COMPARE(text(app), u"Commit 1"_s);

    app.clickCommit(u"Working directory"_s);
    QTRY_COMPARE(labelText(app, u"fileTreeMessage"_s), u"Select a commit to browse its files."_s);
    QCOMPARE(text(app), QString());

    app.clickCommit(u"Commit 1"_s);
    QTRY_COMPARE(text(app), u"Commit 1"_s);
}

void TestFileTree::commitWithoutFilesSaysSo()
{
    const TestRepository repository = Fixtures::empty();
    repository.git({u"commit"_s, u"--quiet"_s, u"--allow-empty"_s, u"--message"_s, u"Nothing"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects().size(), 1);

    app.press(Qt::CTRL | Qt::Key_4);

    QTRY_COMPARE(labelText(app, u"fileTreeMessage"_s), u"This commit has no files."_s);
}

void TestFileTree::refreshKeepsWhatIsShown()
{
    TestRepository repository;
    repository.write(u"src/file"_s, QByteArray("line\n").repeated(500));
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    openTree(app);
    openFolder(app, u"src"_s);
    clickRow(app, u"file"_s);
    QTRY_VERIFY(!text(app).isEmpty());
    auto *view = app.find<QPlainTextEdit>(u"diffText"_s);
    view->setTextCursor(QTextCursor(view->document()->findBlockByNumber(300)));

    repository.git({u"branch"_s, u"other"_s});
    app.press(Qt::Key_F5);

    QTRY_VERIFY(app.find<QTreeView>(u"refsTree"_s)->model()->index(0, 0).data().toString().contains(u"2"_s));
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    QCOMPARE(selectedRow(app), u"file"_s);
    QCOMPARE(view->textCursor().blockNumber(), 300);
}

void TestFileTree::otherRepositoryStartsAfresh()
{
    TestRepository first;
    first.write(u"src/file"_s, "first\n");
    first.commit(u"First"_s);
    TestRepository second;
    second.write(u"src/file"_s, "second\n");
    second.commit(u"Second"_s);
    AppDriver app({first.path()});
    openTree(app);
    openFolder(app, u"src"_s);
    clickRow(app, u"file"_s);
    QTRY_COMPARE(text(app), u"first"_s);

    app.openWithPicker(second.path());

    QTRY_COMPARE(rows(app), QStringList({u"src, folder"_s, u"Second.txt"_s}));
    QCOMPARE(text(app), QString());
    QCOMPARE(notice(app), QString());
}

namespace
{
/// A commit with a few files to look for.
TestRepository searchable()
{
    TestRepository repository;
    repository.write(u"src/main/util.cpp"_s, "util\n");
    repository.write(u"src/Main.cpp"_s, "main\n");
    repository.write(u"docs/domain.md"_s, "domain\n");
    repository.write(u"other"_s, "other\n");
    repository.commit(u"First"_s);
    return repository;
}
}

void TestFileTree::fileIsFoundByName()
{
    const TestRepository repository = searchable();
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_F);
    auto *search = app.find<QLineEdit>(u"fileSearch"_s);
    QVERIFY(search);
    QVERIFY(search->hasFocus());
    QTest::keyClicks(search, u"main"_s);

    // Those with a matching name come before those that are only in a matching folder.
    QTRY_COMPARE(matches(app), QStringList({u"docs/domain.md"_s, u"src/Main.cpp"_s, u"src/main/util.cpp"_s}));
    QTRY_COMPARE(text(app), u"domain"_s);
    QTest::keyClicks(search, u".c"_s);
    QCOMPARE(matches(app), QStringList(u"src/Main.cpp"_s));
    QTRY_COMPARE(text(app), u"main"_s);

    // Enter shows where it is.
    app.press(Qt::Key_Return);
    QCOMPARE(selectedRow(app), u"Main.cpp"_s);
    QCOMPARE(rows(app), QStringList({u"docs, folder"_s, u"src, folder"_s, u"  main, folder"_s, u"  Main.cpp"_s, u"First.txt"_s, u"other"_s}));
    QVERIFY(tree(app)->hasFocus());
    QCOMPARE(search->text(), QString());
    QCOMPARE(text(app), u"main"_s);
}

void TestFileTree::matchesCanBeBrowsed()
{
    const TestRepository repository = searchable();
    AppDriver app({repository.path()});
    openTree(app);
    clickRow(app, u"other"_s);
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_F);
    auto *search = app.find<QLineEdit>(u"fileSearch"_s);
    QTest::keyClicks(search, u"src/"_s);
    QCOMPARE(matches(app).size(), 2);
    QTRY_COMPARE(text(app), u"main"_s);

    app.press(Qt::Key_Down);
    QTRY_COMPARE(text(app), u"util"_s);
    QVERIFY(search->hasFocus());

    auto *list = app.find<QTreeView>(u"fileMatches"_s);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualRect(list->model()->index(0, 0)).center());
    QTRY_COMPARE(text(app), u"main"_s);
    app.press(Qt::Key_Down);
    QTRY_COMPARE(text(app), u"util"_s);

    // Escape goes back to what was shown before.
    app.press(Qt::Key_Escape);
    QCOMPARE(selectedRow(app), u"other"_s);
    QVERIFY(tree(app)->hasFocus());
    QTRY_COMPARE(text(app), u"other"_s);
}

void TestFileTree::searchWithoutMatchesSaysSo()
{
    const TestRepository repository = searchable();
    AppDriver app({repository.path()});
    openTree(app);
    clickRow(app, u"other"_s);
    QTRY_COMPARE(text(app), u"other"_s);

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_F);
    auto *search = app.find<QLineEdit>(u"fileSearch"_s);
    QTest::keyClicks(search, u"xyz"_s);
    QCOMPARE(labelText(app, u"fileTreeMessage"_s), u"No files match the search."_s);
    QCOMPARE(text(app), QString());

    // Enter has nothing to go to.
    app.press(Qt::Key_Return);
    QVERIFY(search->hasFocus());
    QCOMPARE(search->text(), u"xyz"_s);

    app.press(Qt::Key_Escape);
    QCOMPARE(selectedRow(app), u"other"_s);
    QTRY_COMPARE(text(app), u"other"_s);
}

void TestFileTree::searchFollowsTheSelection()
{
    const TestRepository repository = Fixtures::linear(3);
    AppDriver app({repository.path()});
    openTree(app);
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_F);
    QTest::keyClicks(app.find<QLineEdit>(u"fileSearch"_s), u"commit"_s);
    QCOMPARE(matches(app).size(), 3);

    app.clickCommit(u"Commit 2"_s);

    QTRY_COMPARE(matches(app), QStringList({u"Commit 1.txt"_s, u"Commit 2.txt"_s}));
}

void TestFileTree::findNeedsACommit()
{
    const TestRepository repository = Fixtures::linear(1);
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    QAction *find = app.menuItem(u"Navigate"_s, u"Find File…"_s);
    QVERIFY(find);
    QVERIFY(find->isEnabled());

    app.clickCommit(u"Working directory"_s);

    QTRY_VERIFY(!find->isEnabled());
}

void TestFileTree::largeTreeDoesNotFreezeTheWindow()
{
    constexpr int fileCount = 100'000;
    const TestRepository repository = Fixtures::empty();
    QByteArray stream = "blob\nmark :1\ndata 5\ntext\n\ncommit refs/heads/main\ncommitter A <a@example.com> 1700000000 +0000\ndata 5\nLarge\n";
    for (int i = 0; i < fileCount; ++i) {
        // One folder holds half of the files.
        const int folder = i % 2 ? i % 1000 : 0;
        stream += "M 100644 :1 folder" + QByteArray::number(folder) + "/file" + QByteArray::number(i) + ".cpp\n";
    }
    repository.write(u".git/tree"_s, stream);
    repository.git({u"-c"_s, u"alias.import=!git fast-import --quiet <.git/tree"_s, u"import"_s});
    repository.git({u"config"_s, u"core.bare"_s, u"true"_s}); // Otherwise every file counts as deleted.
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects().size(), 1);

    // While the window does anything else, this timer has to wait.
    qint64 longestWait = 0;
    QElapsedTimer sinceLast;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        longestWait = std::max(longestWait, sinceLast.restart());
    });
    sinceLast.start();
    timer.start(0);
    app.press(Qt::CTRL | Qt::Key_4);
    QTRY_VERIFY(!rows(app).isEmpty());
    openFolder(app, u"folder0"_s);    QCOMPARE(tree(app)->model()->rowCount(findRow(app, u"folder0"_s)), fileCount / 2);
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_F);
    for (const QChar character : u"file99999.cpp"_s) {
        QTest::keyClicks(app.find<QLineEdit>(u"fileSearch"_s), QString(character));
        QApplication::processEvents();
    }
    QTRY_COMPARE(matches(app), QStringList(u"folder999/file99999.cpp"_s));
    QTRY_COMPARE(text(app), u"text"_s);

    // It is far less, but the machine may be busy.
    QVERIFY2(longestWait < 1000, qPrintable(u"The window didn't respond for %1 ms"_s.arg(longestWait)));
}

namespace
{
QModelIndex changedFile(const AppDriver &app, const QString &description)
{
    const auto *list = app.find<QTreeWidget>(u"fileList"_s);
    for (int group = 0; list && group < list->topLevelItemCount(); ++group) {
        const QModelIndex heading = list->model()->index(group, 0);
        for (int row = 0; row < list->model()->rowCount(heading); ++row) {
            const QModelIndex file = list->model()->index(row, 0, heading);
            if (file.data(Qt::AccessibleTextRole).toString() == description) {
                return file;
            }
        }
    }
    return {};
}

/// Clicks a file in the Diff tab, given as a screen reader does. The right button opens a menu.
void clickChangedFile(const AppDriver &app, const QString &description, Qt::MouseButton button = Qt::LeftButton)
{
    app.press(Qt::CTRL | Qt::Key_3);
    QTRY_VERIFY(changedFile(app, description).isValid());
    auto *list = app.find<QTreeWidget>(u"fileList"_s);
    const QPoint position = list->visualRect(changedFile(app, description)).center();
    QTest::mouseClick(list->viewport(), button, {}, position);
    if (button == Qt::RightButton) {
        QContextMenuEvent event(QContextMenuEvent::Mouse, position, list->viewport()->mapToGlobal(position));
        QApplication::sendEvent(list->viewport(), &event);
    }
}
}

void TestFileTree::unreadableFileIsReadAgainOnRefresh()
{
    const TestRepository repository = Fixtures::linear(1);
    const QString id = repository.id(u"HEAD:Commit 1.txt"_s);
    const QString object = repository.path(u".git/objects/"_s + id.first(2) + u'/' + id.sliced(2));
    AppDriver app({repository.path()});
    openTree(app);
    QVERIFY(QFile::rename(object, object + u"-moved"_s));

    clickRow(app, u"Commit 1.txt"_s);
    QTRY_VERIFY(app.message().startsWith(u"The files of the commit could not be read."_s));

    QVERIFY(QFile::rename(object + u"-moved"_s, object));
    app.press(Qt::Key_F5);
    QTRY_COMPARE(text(app), u"Commit 1"_s);
    QCOMPARE(selectedRow(app), u"Commit 1.txt"_s);
}

void TestFileTree::changedFileIsShownInTheTree()
{
    TestRepository repository;
    repository.write(u"src/deep/inner.cpp"_s, "one\n");
    repository.write(u"src/other.cpp"_s, "two\n");
    repository.commit(u"First"_s);
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());

    clickChangedFile(app, u"src/deep/inner.cpp, added"_s);
    app.press(Qt::Key_T);
    QTRY_COMPARE(selectedRow(app), u"inner.cpp"_s);
    QTRY_COMPARE(text(app), u"one"_s);
    QVERIFY(tree(app)->hasFocus());

    // A search would hide it, so that ends.
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_F);
    QTest::keyClicks(app.find<QLineEdit>(u"fileSearch"_s), u"first"_s);
    clickChangedFile(app, u"src/other.cpp, added"_s, Qt::RightButton);
    app.choose(u"changedFileMenu"_s, u"Show in File Tree"_s);
    QTRY_COMPARE(selectedRow(app), u"other.cpp"_s);
    QCOMPARE(app.find<QLineEdit>(u"fileSearch"_s)->text(), QString());
    QTRY_COMPARE(text(app), u"two"_s);
}

void TestFileTree::missingFileIsExplained_data()
{
    QTest::addColumn<QString>("replacement");
    QTest::newRow("deleted") << QString();
    QTest::newRow("replaced by a folder") << u"thing/inside"_s;
}

void TestFileTree::missingFileIsExplained()
{
    QFETCH(const QString, replacement);
    TestRepository repository;
    repository.write(u"thing"_s, "a file\n");
    repository.commit(u"First"_s);
    QFile::remove(repository.path(u"thing"_s));
    if (!replacement.isEmpty()) {
        repository.write(replacement, "something quite different\n");
    }
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());

    clickChangedFile(app, u"thing, deleted"_s);
    app.press(Qt::Key_T);

    QTRY_COMPARE(notice(app), u"The selected commit doesn’t have “thing”."_s);
    QVERIFY(rows(app).contains(u"First.txt"_s));
    QCOMPARE(selectedRow(app), QString());

    // Its last version is one commit down.
    app.clickCommit(u"First"_s);
    QTRY_COMPARE(text(app), u"a file"_s);
    QCOMPARE(selectedRow(app), u"thing"_s);
}

void TestFileTree::showInTreeNeedsAChangedFile()
{
    const TestRepository repository = Fixtures::linear(1);
    repository.write(u"Commit 1.txt"_s, "changed\n");
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    clickChangedFile(app, u"Commit 1.txt, added"_s, Qt::RightButton);
    QCOMPARE(app.enabledEntries(u"changedFileMenu"_s), QStringList(u"Show in File Tree"_s));
    app.press(Qt::Key_Escape);

    // T is a letter while the list is being filtered.
    auto *filter = app.find<QLineEdit>(u"fileFilter"_s);
    filter->setFocus();
    app.press(Qt::Key_T);
    QCOMPARE(filter->text().toLower(), u"t"_s);
    QVERIFY(app.shows(u"fileList"_s));

    // Uncommitted work has no tree.
    app.clickCommit(u"Working directory"_s);
    clickChangedFile(app, u"Commit 1.txt, modified"_s, Qt::RightButton);
    QCOMPARE(app.disabledEntries(u"changedFileMenu"_s), QStringList(u"Show in File Tree"_s));
}

void TestFileTree::treeHasAContextMenu()
{
    const TestRepository repository = Fixtures::linear(1);
    AppDriver app({repository.path()});
    openTree(app);
    const auto openMenu = [](QTreeView *view) {
        const QPoint position = view->visualRect(view->model()->index(0, 0)).center();
        QTest::mouseClick(view->viewport(), Qt::RightButton, {}, position);
        QContextMenuEvent event(QContextMenuEvent::Mouse, position, view->viewport()->mapToGlobal(position));
        QApplication::sendEvent(view->viewport(), &event);
    };

    openMenu(tree(app));
    QCOMPARE(selectedRow(app), u"Commit 1.txt"_s);
    app.choose(u"treeFileMenu"_s, u"Find File…"_s);
    auto *search = app.find<QLineEdit>(u"fileSearch"_s);
    QTRY_VERIFY(search->hasFocus());

    QTest::keyClicks(search, u"commit"_s);
    openMenu(app.find<QTreeView>(u"fileMatches"_s));
    QCOMPARE(app.enabledEntries(u"treeFileMenu"_s), QStringList(u"Find File…"_s));
}

APP_TEST_MAIN(TestFileTree)
#include "test_filetree.moc"
