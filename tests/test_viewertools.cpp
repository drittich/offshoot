#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QContextMenuEvent>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextLayout>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

using namespace Qt::StringLiterals;

namespace
{
QPlainTextEdit *textView(const AppDriver &app)
{
    return app.find<QPlainTextEdit>(u"diffText"_s);
}

QString labelText(const AppDriver &app, const QString &name)
{
    const auto *label = app.find<QLabel>(name);
    return label ? label->text() : QString();
}

/// Every line shown.
QStringList lines(const AppDriver &app)
{
    const auto *view = textView(app);
    return view ? view->toPlainText().split(u'\n') : QStringList();
}

/// The line the cursor is on.
QString currentLine(const AppDriver &app)
{
    const auto *view = textView(app);
    return view ? view->textCursor().block().text() : QString();
}

/// The parts of a line that have a format of the given kind, such as a background colour.
QStringList formatted(const AppDriver &app, const QString &line, QTextFormat::Property property)
{
    QStringList parts;
    const auto *view = textView(app);
    for (QTextBlock block = view ? view->document()->begin() : QTextBlock(); block.isValid(); block = block.next()) {
        if (block.text() == line) {
            const auto formats = block.layout()->formats();
            for (const QTextLayout::FormatRange &range : formats) {
                if (range.format.hasProperty(property)) {
                    parts << line.sliced(range.start, range.length);
                }
            }
        }
    }
    return parts;
}

QStringList markedWords(const AppDriver &app, const QString &line)
{
    return formatted(app, line, QTextFormat::BackgroundBrush);
}

QStringList colouredWords(const AppDriver &app, const QString &line)
{
    return formatted(app, line, QTextFormat::ForegroundBrush);
}

/// Opens a repository's latest changes and clicks a file, leaving the focus in the list.
void openFile(const AppDriver &app, const QString &file)
{
    QTRY_VERIFY(!app.subjects().isEmpty());
    app.press(Qt::CTRL | Qt::Key_3);
    auto *list = app.find<QTreeWidget>(u"fileList"_s);
    QVERIFY(list);
    const auto find = [list, file]() -> QTreeWidgetItem * {
        for (QTreeWidgetItemIterator it(list); *it; ++it) {
            if ((*it)->data(0, Qt::AccessibleTextRole).toString().startsWith(file + u", "_s)) {
                return *it;
            }
        }
        return nullptr;
    };
    QTRY_VERIFY(find());
    QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(find()).center());
}

/// Opens a file's changes and clicks into its text.
void openText(const AppDriver &app, const QString &file)
{
    openFile(app, file);
    QTRY_VERIFY(app.shows(u"diffText"_s));
    QTest::mouseClick(textView(app)->viewport(), Qt::LeftButton, {}, QPoint(5, 5));
    QVERIFY(textView(app)->hasFocus());
}

/// A repository whose latest commit changes one file.
TestRepository changed(const QString &file, const QByteArray &before, const QByteArray &after)
{
    TestRepository repository;
    repository.write(file, before);
    repository.commit(u"First"_s);
    repository.write(file, after);
    repository.commit(u"Second"_s);
    return repository;
}

/// The lines "line <first>" to "line <last>", except that those in @p edited have " edited" after them.
QByteArray numbered(int first, int last, const QList<int> &edited = {})
{
    QByteArray text;
    for (int i = first; i <= last; ++i) {
        text += "line " + QByteArray::number(i) + (edited.contains(i) ? " edited\n" : "\n");
    }
    return text;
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

/// The tools for reading a diff: colours, search, moving around, context and pictures.
class TestViewerTools : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void changedWordsAreMarked_data();
    void changedWordsAreMarked();
    void wordMarksCanBeSwitchedOff();
    void syntaxIsColoured();
    void syntaxColoursCanBeSwitchedOff();
    void keysMoveBetweenChanges();
    void contextCanBeChanged();
    void changingContextKeepsThePlace();
    void entireLargeFileIsLoadedOnRequest();
    void whitespaceCanBeIgnored();
    void whitespaceOnlyChangeIsExplained();
    void renameWithWhitespaceChangeIsExplained();
    void textCanBeFound();
    void goesToLine();
    void imagesAreShown_data();
    void imagesAreShown();
    void damagedImageIsDescribed();
    void uncommittedImagesAreShown();
    void optionsWorkForUncommittedChanges_data();
    void optionsWorkForUncommittedChanges();
    void refreshKeepsThePlace();
    void keysWorkOnlyInTheViewer();
    void lettersAreTypedInTheFindField();
    void menuOffersWhatApplies();
};

void TestViewerTools::changedWordsAreMarked_data()
{
    QTest::addColumn<QByteArray>("before");
    QTest::addColumn<QByteArray>("after");
    QTest::addColumn<QString>("line");
    QTest::addColumn<QStringList>("words");

    QTest::newRow("removed word") << QByteArray("a count = 1;\n") << QByteArray("a total = 1;\n") << u"-a count = 1;"_s << QStringList{u"count"_s};
    QTest::newRow("added word") << QByteArray("a count = 1;\n") << QByteArray("a total = 1;\n") << u"+a total = 1;"_s << QStringList{u"total"_s};
    QTest::newRow("several words") << QByteArray("one two three four\n") << QByteArray("1 two three 4\n") << u"+1 two three 4"_s << QStringList{u"1"_s, u"4"_s};
    QTest::newRow("only an insertion") << QByteArray("call(a);\n") << QByteArray("call(a, b);\n") << u"-call(a);"_s << QStringList{};
    QTest::newRow("not latin") << QByteArray("größe 😀 bleibt gleich\n") << QByteArray("größe 😁 bleibt gleich\n") << u"+größe 😁 bleibt gleich"_s
                               << QStringList{u"😁"_s};
    // The changed line is matched with the one it came from, not the one in the same position.
    QTest::newRow("line added above") << QByteArray("set the width to 10\n") << QByteArray("something new\nset the width to 20\n") << u"+set the width to 20"_s
                                      << QStringList{u"20"_s};
    QTest::newRow("unrelated lines") << QByteArray("set the width to 10\n") << QByteArray("something new\n") << u"+something new"_s << QStringList{};
    QTest::newRow("no final newline") << QByteArray("keep the old") << QByteArray("keep the new") << u"+keep the new"_s << QStringList{u"new"_s};
}

void TestViewerTools::changedWordsAreMarked()
{
    QFETCH(const QByteArray, before);
    QFETCH(const QByteArray, after);
    QFETCH(const QString, line);
    QFETCH(const QStringList, words);
    const TestRepository repository = changed(u"file"_s, before, after);
    AppDriver app({repository.path()});
    openText(app, u"file"_s);

    QVERIFY(lines(app).contains(line));
    QTRY_COMPARE(markedWords(app, line), words);
}

void TestViewerTools::wordMarksCanBeSwitchedOff()
{
    const TestRepository repository = changed(u"file"_s, "old word\n", "new word\n");
    const QString line = u"+new word"_s;
    {
        AppDriver app({repository.path()});
        openText(app, u"file"_s);
        QTRY_COMPARE(markedWords(app, line), QStringList(u"new"_s));

        app.press(Qt::CTRL | Qt::Key_D);
        QTRY_COMPARE(markedWords(app, line), QStringList());
        app.press(Qt::CTRL | Qt::Key_D);
        QTRY_COMPARE(markedWords(app, line), QStringList(u"new"_s));
        app.press(Qt::CTRL | Qt::Key_D);
    }
    AppDriver app({repository.path()});
    openText(app, u"file"_s);
    QCOMPARE(markedWords(app, line), QStringList());
}

void TestViewerTools::syntaxIsColoured()
{
    // The comment starts only on the new side, so the same words are code on one and a comment on the other.
    const TestRepository repository = changed(u"main.cpp"_s, "int a;\nreturn 1;\n", "/*\nint a;\nreturn 2;\n*/\n");
    AppDriver app({repository.path()});
    openText(app, u"main.cpp"_s);

    QTRY_VERIFY(colouredWords(app, u"-return 1;"_s).contains(u"1"_s));
    QTRY_COMPARE(colouredWords(app, u"+return 2;"_s), QStringList(u"return 2;"_s));
}

void TestViewerTools::syntaxColoursCanBeSwitchedOff()
{
    const TestRepository repository = changed(u"main.cpp"_s, "return 1;\n", "return 2;\n");
    const QString line = u"+return 2;"_s;
    {
        AppDriver app({repository.path()});
        openText(app, u"main.cpp"_s);
        QTRY_VERIFY(!colouredWords(app, line).isEmpty());

        app.press(Qt::Key_X);
        QTRY_COMPARE(colouredWords(app, line), QStringList());
        QCOMPARE(markedWords(app, line), QStringList(u"2"_s));
        app.press(Qt::Key_X);
        QTRY_VERIFY(!colouredWords(app, line).isEmpty());
        app.press(Qt::Key_X);
    }
    AppDriver app({repository.path()});
    openText(app, u"main.cpp"_s);
    QTRY_COMPARE(markedWords(app, line), QStringList(u"2"_s));
    QCOMPARE(colouredWords(app, line), QStringList());
}

void TestViewerTools::keysMoveBetweenChanges()
{
    // Lines 10 and 11 are one change; 13 is another in the same hunk, and 40 is in the next.
    const TestRepository repository = changed(u"file"_s, numbered(1, 50), numbered(1, 50, {10, 11, 13, 40}));
    AppDriver app({repository.path()});
    openText(app, u"file"_s);

    app.press(Qt::ALT | Qt::Key_Down);
    QCOMPARE(currentLine(app), u"-line 10"_s);
    app.press(Qt::ALT | Qt::Key_Down);
    QCOMPARE(currentLine(app), u"-line 13"_s);
    app.press(Qt::ALT | Qt::Key_Down);
    QCOMPARE(currentLine(app), u"-line 40"_s);
    app.press(Qt::ALT | Qt::Key_Down);
    QCOMPARE(currentLine(app), u"-line 40"_s);

    app.press(Qt::ALT | Qt::Key_Up);
    QCOMPARE(currentLine(app), u"-line 13"_s);
    app.press(Qt::Key_Down);
    app.press(Qt::ALT | Qt::Key_Up);
    QCOMPARE(currentLine(app), u"-line 13"_s);
    app.press(Qt::ALT | Qt::Key_Up);
    app.press(Qt::ALT | Qt::Key_Up);
    QCOMPARE(currentLine(app), u"-line 10"_s);
}

void TestViewerTools::contextCanBeChanged()
{
    TestRepository repository;
    repository.write(u"file"_s, numbered(1, 40));
    repository.write(u"other"_s, numbered(1, 40));
    repository.commit(u"First"_s);
    repository.write(u"file"_s, numbered(1, 40, {20}));
    repository.write(u"other"_s, numbered(1, 40, {20}));
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openText(app, u"file"_s);
    // The first and last lines of context.
    const auto shown = [&app] {
        const QStringList context = lines(app).filter(QRegularExpression(u"^ "_s));
        return QStringList{context.value(0), context.isEmpty() ? QString() : context.last()};
    };
    QCOMPARE(shown(), QStringList({u" line 17"_s, u" line 23"_s}));

    app.press(Qt::CTRL | Qt::Key_Plus);
    QTRY_COMPARE(shown(), QStringList({u" line 16"_s, u" line 24"_s}));
    app.press(Qt::CTRL | Qt::Key_Minus);
    app.press(Qt::CTRL | Qt::Key_Minus);
    QTRY_COMPARE(shown(), QStringList({u" line 18"_s, u" line 22"_s}));

    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_COMPARE(shown(), QStringList({u" line 1"_s, u" line 40"_s}));
    openText(app, u"other"_s);
    QTRY_COMPARE(shown(), QStringList({u" line 1"_s, u" line 40"_s}));
    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_COMPARE(shown(), QStringList({u" line 18"_s, u" line 22"_s}));

    for (int i = 0; i < 4; ++i) {
        app.press(Qt::CTRL | Qt::Key_Minus);
    }
    QTRY_COMPARE(shown(), QStringList({QString(), QString()}));
    app.press(Qt::CTRL | Qt::Key_Plus);
    QTRY_COMPARE(shown(), QStringList({u" line 19"_s, u" line 21"_s}));
}

void TestViewerTools::changingContextKeepsThePlace()
{
    const TestRepository repository = changed(u"file"_s, numbered(1, 400), numbered(1, 400, {200, 300}));
    AppDriver app({repository.path()});
    openText(app, u"file"_s);
    app.press(Qt::ALT | Qt::Key_Down);
    app.press(Qt::ALT | Qt::Key_Down);
    QCOMPARE(currentLine(app), u"-line 300"_s);

    app.press(Qt::CTRL | Qt::Key_E);

    QTRY_VERIFY(lines(app).size() > 400);
    QCOMPARE(currentLine(app), u"-line 300"_s);
    const QPlainTextEdit *view = textView(app);
    QVERIFY(view->viewport()->rect().contains(view->cursorRect()));
}

void TestViewerTools::entireLargeFileIsLoadedOnRequest()
{
    const QByteArray filler = QByteArray("a line of generated text\n").repeated(60000);
    const TestRepository repository = changed(u"file"_s, filler + "old\n", filler + "new\n");
    AppDriver app({repository.path()});
    openText(app, u"file"_s);

    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_VERIFY(app.shows(u"loadDiff"_s));

    // The viewer still has the focus, so the same key goes back.
    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_VERIFY(app.shows(u"diffText"_s));
    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_VERIFY(app.shows(u"loadDiff"_s));

    QTest::mouseClick(app.find(u"loadDiff"_s), Qt::LeftButton);
    QTRY_VERIFY(lines(app).size() > 60000);
    app.press(Qt::CTRL | Qt::Key_End);
    QCOMPARE(currentLine(app), u"+new"_s);
}

void TestViewerTools::whitespaceCanBeIgnored()
{
    const TestRepository repository = changed(u"file"_s, "a\nb  c\nd\n", "a\n\tb c\nD\n");
    AppDriver app({repository.path()});
    openText(app, u"file"_s);
    const auto changes = [&app] {
        return lines(app).filter(QRegularExpression(u"^[-+](?![-+])"_s));
    };
    const QStringList all{u"-b  c"_s, u"-d"_s, u"+\tb c"_s, u"+D"_s};
    QCOMPARE(changes(), all);
    QVERIFY(!app.shows(u"whitespaceIgnored"_s));

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    QTRY_COMPARE(changes(), QStringList({u"-d"_s, u"+D"_s}));
    QVERIFY(app.shows(u"whitespaceIgnored"_s));

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    QTRY_COMPARE(changes(), all);
    QVERIFY(!app.shows(u"whitespaceIgnored"_s));
}

void TestViewerTools::whitespaceOnlyChangeIsExplained()
{
    const TestRepository repository = changed(u"file"_s, "a\n", "  a\n");
    AppDriver app({repository.path()});
    openText(app, u"file"_s);

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"Only whitespace was changed."_s);

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    QTRY_VERIFY(lines(app).contains(u"+  a"_s));
}

void TestViewerTools::renameWithWhitespaceChangeIsExplained()
{
    TestRepository repository;
    repository.write(u"old"_s, numbered(1, 20));
    repository.commit(u"First"_s);
    repository.git({u"mv"_s, u"old"_s, u"new"_s});
    repository.write(u"new"_s, numbered(1, 19) + "  line 20\n");
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openText(app, u"old → new"_s);

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);

    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"The file was renamed from old.\nOnly whitespace was changed."_s);
}

void TestViewerTools::textCanBeFound()
{
    const TestRepository repository = changed(u"file"_s, "x\n", "Apple one\npear\napple two\nplum\n");
    AppDriver app({repository.path()});
    openText(app, u"file"_s);
    const auto selected = [&app]() -> QString {
        return textView(app)->textCursor().selectedText() + u" in "_s + currentLine(app);
    };

    app.press(Qt::CTRL | Qt::Key_F);
    auto *field = app.find<QLineEdit>(u"findField"_s);
    QVERIFY(field);
    QVERIFY(field->hasFocus());
    QTest::keyClicks(field, u"apple"_s);
    QCOMPARE(selected(), u"Apple in +Apple one"_s);
    app.press(Qt::Key_Return);
    QCOMPARE(selected(), u"apple in +apple two"_s);

    app.press(Qt::Key_Escape);
    QVERIFY(!app.shows(u"findField"_s));
    QVERIFY(textView(app)->hasFocus());

    app.press(Qt::SHIFT | Qt::Key_F3);
    QCOMPARE(selected(), u"Apple in +Apple one"_s);
    app.press(Qt::Key_F3);
    QCOMPARE(selected(), u"apple in +apple two"_s);
    // It starts again at the other end.
    app.press(Qt::Key_F3);
    QCOMPARE(selected(), u"Apple in +Apple one"_s);
    app.press(Qt::SHIFT | Qt::Key_F3);
    QCOMPARE(selected(), u"apple in +apple two"_s);

    app.press(Qt::CTRL | Qt::Key_F);
    QTest::keyClicks(field, u"cherry"_s);
    QCOMPARE(labelText(app, u"findMessage"_s), u"Not found"_s);
    app.press(Qt::CTRL | Qt::Key_A);
    QTest::keyClicks(field, u"plum"_s);
    QCOMPARE(selected(), u"plum in +plum"_s);
    QCOMPARE(labelText(app, u"findMessage"_s), QString());
}

void TestViewerTools::goesToLine()
{
    const TestRepository repository = changed(u"file"_s, numbered(1, 50), "added\n" + numbered(1, 50, {40}));
    AppDriver app({repository.path()});
    openText(app, u"file"_s);

    // The numbers are those of the new file.
    app.press(Qt::CTRL | Qt::Key_G);
    QVERIFY(app.find(u"lineField"_s) && app.find(u"lineField"_s)->hasFocus());
    QTest::keyClicks(app.find(u"lineField"_s), u"x41"_s);
    app.press(Qt::Key_Return);
    QCOMPARE(currentLine(app), u"+line 40 edited"_s);
    QVERIFY(!app.shows(u"lineField"_s));
    QVERIFY(textView(app)->hasFocus());

    app.press(Qt::CTRL | Qt::Key_G);
    QTest::keyClicks(app.find(u"lineField"_s), u"20"_s);
    app.press(Qt::Key_Return);
    QCOMPARE(labelText(app, u"lineMessage"_s), u"Line 20 isn't shown. Show the entire file to go to it."_s);
    QCOMPARE(currentLine(app), u"+line 40 edited"_s);

    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_VERIFY(lines(app).size() > 50);
    app.press(Qt::Key_Return);
    QCOMPARE(currentLine(app), u" line 19"_s);

    app.press(Qt::CTRL | Qt::Key_G);
    QTest::keyClicks(app.find(u"lineField"_s), u"99"_s);
    app.press(Qt::Key_Return);
    QCOMPARE(labelText(app, u"lineMessage"_s), u"The last line is 51."_s);
    app.press(Qt::Key_Escape);
    QVERIFY(!app.shows(u"lineField"_s));
}

void TestViewerTools::imagesAreShown_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("before");
    QTest::addColumn<QString>("after");
    QTest::newRow("changed") << u"changed.png"_s << u"Before: 4 × 3 pixels"_s << u"After: 6 × 5 pixels"_s;
    QTest::newRow("added") << u"new.png"_s << QString() << u"Added: 7 × 2 pixels"_s;
    QTest::newRow("deleted") << u"gone.png"_s << u"Deleted: 8 × 1 pixels"_s << QString();
}

void TestViewerTools::imagesAreShown()
{
    QFETCH(const QString, file);
    QFETCH(const QString, before);
    QFETCH(const QString, after);
    TestRepository repository;
    repository.write(u"changed.png"_s, png(4, 3));
    repository.write(u"gone.png"_s, png(8, 1));
    repository.commit(u"First"_s);
    repository.write(u"changed.png"_s, png(6, 5));
    repository.write(u"new.png"_s, png(7, 2));
    QFile::remove(repository.path(u"gone.png"_s));
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});

    openFile(app, file);

    QTRY_VERIFY(app.shows(u"imageBefore"_s) || app.shows(u"imageAfter"_s));
    QCOMPARE(labelText(app, u"captionBefore"_s), before);
    QCOMPARE(labelText(app, u"captionAfter"_s), after);
    for (const QString &side : {before.isEmpty() ? QString() : u"imageBefore"_s, after.isEmpty() ? QString() : u"imageAfter"_s}) {
        if (!side.isEmpty()) {
            QWidget *picture = app.find(side);
            QVERIFY(picture);
            QCOMPARE(picture->grab().toImage().pixelColor(picture->rect().center()), QColor(Qt::red));
        }
    }
}

void TestViewerTools::damagedImageIsDescribed()
{
    const TestRepository repository = changed(u"bad.png"_s, QByteArray("\0\1", 2), QByteArray("\0\2", 2));
    AppDriver app({repository.path()});

    openFile(app, u"bad.png"_s);

    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"This binary file was changed."_s);
}

void TestViewerTools::uncommittedImagesAreShown()
{
    TestRepository repository;
    repository.write(u"image.png"_s, png(4, 3));
    repository.commit(u"First"_s);
    repository.write(u"image.png"_s, png(5, 4));
    repository.git({u"add"_s, u"image.png"_s});
    repository.write(u"image.png"_s, png(6, 5));
    repository.write(u"new.png"_s, png(7, 2));
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());

    app.clickCommit(u"Working directory"_s);
    openFile(app, u"image.png"_s);
    QTRY_COMPARE(labelText(app, u"captionAfter"_s), u"After: 6 × 5 pixels"_s);
    QCOMPARE(labelText(app, u"captionBefore"_s), u"Before: 5 × 4 pixels"_s);
    openFile(app, u"new.png"_s);
    QTRY_COMPARE(labelText(app, u"captionAfter"_s), u"Added: 7 × 2 pixels"_s);

    app.clickCommit(u"Commit index"_s);
    openFile(app, u"image.png"_s);
    QTRY_COMPARE(labelText(app, u"captionAfter"_s), u"After: 5 × 4 pixels"_s);
    QCOMPARE(labelText(app, u"captionBefore"_s), u"Before: 4 × 3 pixels"_s);
}

void TestViewerTools::optionsWorkForUncommittedChanges_data()
{
    QTest::addColumn<QString>("row");
    QTest::newRow("working directory") << u"Working directory"_s;
    QTest::newRow("commit index") << u"Commit index"_s;
}

void TestViewerTools::optionsWorkForUncommittedChanges()
{
    QFETCH(const QString, row);
    TestRepository repository;
    repository.write(u"file"_s, numbered(1, 40));
    repository.write(u"mode"_s, "a script\n");
    repository.write(u"spaces"_s, "a b\n");
    repository.commit(u"First"_s);
    repository.write(u"file"_s, numbered(1, 19) + "  line 20\n" + numbered(21, 40, {30}));
    repository.write(u"spaces"_s, "a  b\n");
    QFile::setPermissions(repository.path(u"mode"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    if (row == u"Commit index"_s) {
        repository.git({u"add"_s, u"--all"_s});
    }
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.clickCommit(row);
    openText(app, u"file"_s);
    QVERIFY(lines(app).contains(u"+  line 20"_s));
    QVERIFY(!lines(app).contains(u" line 1"_s));

    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_VERIFY(lines(app).contains(u" line 1"_s));
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    QTRY_VERIFY(!lines(app).contains(u"+  line 20"_s));
    QVERIFY(lines(app).contains(u"+line 30 edited"_s));

    openFile(app, u"spaces"_s);
    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"Only whitespace was changed."_s);
    openFile(app, u"mode"_s);
    QTRY_COMPARE(labelText(app, u"diffNotice"_s), u"The file mode changed from 100644 to 100755 (now executable)."_s);
}

void TestViewerTools::refreshKeepsThePlace()
{
    TestRepository repository;
    repository.write(u"file"_s, numbered(1, 400));
    repository.commit(u"First"_s);
    repository.write(u"file"_s, numbered(1, 400, {100, 200, 300}));
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.selectedSubjects().isEmpty());
    app.clickCommit(u"Working directory"_s);
    openText(app, u"file"_s);
    app.press(Qt::ALT | Qt::Key_Down);
    app.press(Qt::ALT | Qt::Key_Down);
    QCOMPARE(currentLine(app), u"-line 200"_s);

    repository.write(u"file"_s, numbered(1, 400, {200, 300}));
    app.press(Qt::Key_F5);

    QTRY_VERIFY(!lines(app).contains(u"-line 100"_s));
    QCOMPARE(currentLine(app), u"-line 200"_s);
    QVERIFY(textView(app)->hasFocus());
}

void TestViewerTools::keysWorkOnlyInTheViewer()
{
    const TestRepository repository = changed(u"main.cpp"_s, numbered(1, 40) + "return 1;\n", numbered(1, 40) + "return 2;\n");
    AppDriver app({repository.path()});
    openText(app, u"main.cpp"_s);
    const qsizetype count = lines(app).size();
    QTRY_VERIFY(!colouredWords(app, u"+return 2;"_s).isEmpty());

    app.find(u"fileList"_s)->setFocus();
    app.press(Qt::Key_X);
    app.press(Qt::CTRL | Qt::Key_D);
    app.press(Qt::CTRL | Qt::Key_E);
    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_E);

    // One more line of context appears, which it wouldn't if the entire file had been chosen.
    textView(app)->setFocus();
    app.press(Qt::CTRL | Qt::Key_Plus);
    QTRY_COMPARE(lines(app).size(), count + 1);
    QVERIFY(!colouredWords(app, u"+return 2;"_s).isEmpty());
    QCOMPARE(markedWords(app, u"+return 2;"_s), QStringList(u"2"_s));
    QVERIFY(!currentLine(app).startsWith(u'-'));
}

void TestViewerTools::lettersAreTypedInTheFindField()
{
    const TestRepository repository = changed(u"main.cpp"_s, "return 1;\n", "return 2;\n");
    AppDriver app({repository.path()});
    openText(app, u"main.cpp"_s);
    QTRY_VERIFY(!colouredWords(app, u"+return 2;"_s).isEmpty());

    app.press(Qt::CTRL | Qt::Key_F);
    app.press(Qt::Key_X);

    QCOMPARE(app.find<QLineEdit>(u"findField"_s)->text().toLower(), u"x"_s);
    QVERIFY(!colouredWords(app, u"+return 2;"_s).isEmpty());
}

void TestViewerTools::menuOffersWhatApplies()
{
    TestRepository repository;
    repository.write(u"file"_s, "old\n");
    repository.write(u"image.png"_s, png(2, 2));
    repository.commit(u"First"_s);
    repository.write(u"file"_s, "new\n");
    repository.write(u"image.png"_s, png(3, 3));
    repository.commit(u"Second"_s);
    AppDriver app({repository.path()});
    openText(app, u"file"_s);
    const auto openMenu = [&app](const QString &widget) {
        auto *target = app.find(widget);
        if (const auto *area = qobject_cast<QAbstractScrollArea *>(target)) {
            target = area->viewport();
        }
        QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(5, 5), target->mapToGlobal(QPoint(5, 5)));
        QApplication::sendEvent(target, &event);
    };

    openMenu(u"diffText"_s);
    QVERIFY(app.enabledEntries(u"viewerMenu"_s).contains(u"Show Entire File"_s));
    QVERIFY(app.enabledEntries(u"viewerMenu"_s).contains(u"Next Change"_s));
    QVERIFY(app.disabledEntries(u"viewerMenu"_s).contains(u"Copy"_s));
    app.choose(u"viewerMenu"_s, u"Ignore Whitespace Changes"_s);
    QTRY_VERIFY(app.shows(u"whitespaceIgnored"_s));

    openFile(app, u"image.png"_s);
    QTRY_VERIFY(app.shows(u"imageAfter"_s));
    openMenu(u"imageAfter"_s);
    QVERIFY(app.disabledEntries(u"viewerMenu"_s).contains(u"Next Change"_s));
    QVERIFY(app.disabledEntries(u"viewerMenu"_s).contains(u"Find…"_s));
}

APP_TEST_MAIN(TestViewerTools)
#include "test_viewertools.moc"
