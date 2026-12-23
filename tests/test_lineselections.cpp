#include "partialstaging.h"

#include "app/application.h"
#include "harness/environment.h"

/// Stages, unstages and discards many different selections of lines. The rest is in test_partialstaging.cpp.
/// CTest runs this in several parts at once: see isInThisPart().
class TestLineSelections : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void everySubsetOfAHunk_data();
    void everySubsetOfAHunk();
    void endOfFileAndBytes_data();
    void endOfFileAndBytes();
};

void TestLineSelections::everySubsetOfAHunk_data()
{
    QTest::addColumn<Qt::Key>("action");
    QTest::addColumn<QByteArray>("lineEnd");
    QTest::addColumn<bool>("oldHasNewline");
    QTest::addColumn<bool>("newHasNewline");
    int row = 0;
    const auto add = [&row](const QString &name, Qt::Key action, const QByteArray &lineEnd, bool oldHasNewline, bool newHasNewline) {
        if (isInThisPart(row++)) {
            QTest::newRow(qPrintable(name)) << action << lineEnd << oldHasNewline << newHasNewline;
        }
    };
    for (const auto &[name, action] : {std::pair(u"stage"_s, Qt::Key_S), std::pair(u"unstage"_s, Qt::Key_U), std::pair(u"discard"_s, Qt::Key_R)}) {
        add(name, action, {}, true, true);
        add(name + u", CRLF"_s, action, "\r", true, true);
        add(name + u", no newline before"_s, action, {}, false, true);
        add(name + u", no newline after"_s, action, {}, true, false);
    }
}

void TestLineSelections::everySubsetOfAHunk()
{
    QFETCH(const Qt::Key, action);
    QFETCH(const QByteArray, lineEnd);
    QFETCH(const bool, oldHasNewline);
    QFETCH(const bool, newHasNewline);
    struct Change {
        char sign;
        Line line;
    };
    // As Git shows it: one hunk with four changed lines.
    const QList<Change> diff{{' ', {"a" + lineEnd}},
                             {'-', {"b" + lineEnd}},
                             {'+', {"B" + lineEnd}},
                             {' ', {"c" + lineEnd}},
                             {'-', {"d" + lineEnd, oldHasNewline}},
                             {'+', {"D" + lineEnd, newHasNewline}}};
    const QList<int> changed{1, 2, 4, 5};
    constexpr unsigned subsets = 1U << 4;

    // One file for each subset.
    const auto contents = [&diff](char leftOut) {
        QList<Line> lines;
        for (const Change &change : diff) {
            if (change.sign != leftOut) {
                lines << change.line;
            }
        }
        return joined(lines);
    };
    TestRepository repository;
    for (unsigned subset = 1; subset < subsets; ++subset) {
        repository.write(QString::number(subset + 10), contents('+'));
    }
    repository.commit(u"First"_s);
    for (unsigned subset = 1; subset < subsets; ++subset) {
        repository.write(QString::number(subset + 10), contents('-'));
    }
    if (action == Qt::Key_U) {
        repository.git({u"add"_s, u"--all"_s});
    }
    AppDriver app({repository.path()});

    for (unsigned subset = 1; subset < subsets; ++subset) {
        const QString name = QString::number(subset + 10);
        showFile(app, action == Qt::Key_U ? stagedList : unstagedList, name);
        const auto isSelected = [&](int position) { return (subset >> changed.indexOf(position)) & 1U; };
        const auto text = [&](int position) { return QChar::fromLatin1(diff[position].sign) + QString::fromLatin1(diff[position].line.text).trimmed(); };
        QStringList left;
        for (const int position : changed) {
            left << text(position);
        }
        QTRY_COMPARE(changes(app), left);
        for (int position = 0; position < diff.size(); ++position) {
            if (!changed.contains(position) || !isSelected(position)) {
                continue;
            }
            // Neighbouring lines are selected together, others one after another.
            const int first = position;
            while (changed.contains(position + 1) && isSelected(position + 1)) {
                ++position;
            }
            select(app, text(first), text(position));
            act(app, action);
            for (int done = first; done <= position; ++done) {
                left.removeOne(text(done));
            }
            if (left.isEmpty()) {
                QTRY_VERIFY(!files(app, action == Qt::Key_U ? stagedList : unstagedList).contains(name + u", modified"_s));
            } else {
                QTRY_COMPARE(changesOfText(app), left);
            }
        }

        // An action moves the file from one side of the comparison to the other, line by line.
        QList<Line> expected;
        for (int position = 0; position < diff.size(); ++position) {
            const char sign = diff[position].sign;
            const bool isAfter = (action == Qt::Key_S) == bool(changed.contains(position) && isSelected(position));
            if (sign == ' ' || (sign == '+') == isAfter) {
                expected << diff[position].line;
            }
        }
        QCOMPARE(result(repository, name, action), joined(expected));

        if (oldHasNewline && newHasNewline) {
            // Git agrees about which changes are on which side.
            QByteArrayList chosen;
            QByteArrayList others;
            for (const int position : changed) {
                (isSelected(position) ? chosen : others) << diff[position].sign + diff[position].line.text;
            }
            std::ranges::sort(chosen);
            std::ranges::sort(others);
            const QByteArrayList stagedLines = changedLines(repository, {u"--cached"_s}, name);
            const QByteArrayList unstagedLines = changedLines(repository, {}, name);
            QCOMPARE(stagedLines, action == Qt::Key_S ? chosen : action == Qt::Key_U ? others : QByteArrayList());
            QCOMPARE(unstagedLines, action == Qt::Key_S || action == Qt::Key_R ? others : chosen);
        }
    }
}

void TestLineSelections::endOfFileAndBytes_data()
{
    QTest::addColumn<Qt::Key>("action");
    QTest::addColumn<QByteArray>("before");
    QTest::addColumn<QByteArray>("after");
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("to");
    QTest::addColumn<QByteArray>("expected");
    int row = 0;
    const auto add = [&row](const char *name, Qt::Key action, const QByteArray &before, const QByteArray &after, const QString &from, const QString &to, const QByteArray &expected) {
        if (isInThisPart(row++)) {
            QTest::newRow(name) << action << before << after << from << to << expected;
        }
    };
    add("stage a line after one without newline", Qt::Key_S, "a\nb", "a\nb\nc\nd\n", u"+c"_s, {}, "a\nb\nc\n");
    add("stage a line before one that gains a newline", Qt::Key_S, "b", "new\nb\nc\n", u"+new"_s, {}, "new\nb");
    add("stage only the newline", Qt::Key_S, "a\nb", "a\nb\n", u"-b"_s, u"+b"_s, "a\nb\n");
    add("stage only the lack of a newline", Qt::Key_S, "a\nb\n", "a\nb", u"-b"_s, u"+b"_s, "a\nb");
    add("stage a last line without newline", Qt::Key_S, "a\n", "a\nb\nc", u"+c"_s, {}, "a\nc");
    add("stage all but a last line without newline", Qt::Key_S, "a\n", "a\nb\nc", u"+b"_s, {}, "a\nb\n");
    add("stage a removal before a lost newline", Qt::Key_S, "a\nb\nc\n", "a\nb", u"-c"_s, {}, "a\nb\n");
    add("stage a CRLF line after one without newline", Qt::Key_S, "a\r\nb", "a\r\nb\r\nc\r\n", u"+c"_s, {}, "a\r\nb\r\nc\r\n");
    add("stage from CRLF to LF", Qt::Key_S, "a\r\nb\r\n", "a\nb\n", u"-a␍"_s, u"-b␍"_s, "");
    add("unstage a removal after a line that lost its newline", Qt::Key_U, "a\nb\nc\n", "a\nb", u"-c"_s, {}, "a\nb\nc\n");
    add("discard a removal after a line that lost its newline", Qt::Key_R, "a\nb\nc\n", "a\nb", u"-c"_s, {}, "a\nb\nc\n");
    add("unstage an added line after one without newline", Qt::Key_U, "a\nb", "a\nb\nc\n", u"+c"_s, {}, "a\nb\n");
    add("discard an added line after one without newline", Qt::Key_R, "a\nb", "a\nb\nc\n", u"+c"_s, {}, "a\nb\n");
    add("discard all changes at the end", Qt::Key_R, "a\nb", "a\nb\nc\n", u"-b"_s, u"+c"_s, "a\nb");
    add("discard a removed CRLF line at the end", Qt::Key_R, "a\r\nb\r\nc\r\n", "a\r\nb", u"-c"_s, {}, "a\r\nb\r\nc\r\n");
    add("mixed line endings", Qt::Key_S, "a\nb\r\nc\n", "a\nx\r\ny\nb\r\nc\n", u"+x␍"_s, {}, "a\nx\r\nb\r\nc\n");
    add("invalid UTF-8", Qt::Key_S, "caf\xe9\n1\n", "caf\xe9\ncr\xe8me\n1\n2\n", u"+cr�me"_s, {}, "caf\xe9\ncr\xe8me\n1\n");
    add("invalid UTF-8 beside the change", Qt::Key_R, "caf\xe9\n1\n", "caf\xe9\ncr\xe8me\n1\n2\n", u"+2"_s, {}, "caf\xe9\ncr\xe8me\n1\n");
    add("control characters", Qt::Key_S, "1\n", "1\na\x01\x0c\x1b\n2\n", u"+a␁␌␛"_s, {}, "1\na\x01\x0c\x1b\n");
    add("lines that look like a patch", Qt::Key_S, "-- a\n", "@@ -1 +1 @@\n++ b\n\\ No newline at end of file\n-- a\nz\n", u"+++ b"_s, u"+\\ No newline at end of file"_s,
        "++ b\n\\ No newline at end of file\n-- a\n");
    add("trailing spaces and blank lines", Qt::Key_S, "\n\na\n", "\n \n\n\t \na  \n", u"-a"_s, u"+a  "_s, "\n\n\t \na  \n");
    add("emptied file", Qt::Key_S, "a\nb\n", "", u"-a"_s, u"-b"_s, "");
    add("fill an empty file", Qt::Key_S, "", "a\nb\n", u"+b"_s, {}, "b\n");
    add("unstage all of a filled file", Qt::Key_U, "", "a\nb\n", u"+a"_s, u"+b"_s, "");
    add("repeated lines", Qt::Key_S, "x\nx\nx\nx\nx\nx\nx\nx\nx\nx\n", "x\nx\nx\nx\nx\nx\ny\nx\nx\nx\nx\nz\n", u"+y"_s, {}, "x\nx\nx\nx\nx\nx\ny\nx\nx\nx\nx\n");
}

void TestLineSelections::endOfFileAndBytes()
{
    QFETCH(const Qt::Key, action);
    QFETCH(const QByteArray, before);
    QFETCH(const QByteArray, after);
    QFETCH(const QString, from);
    QFETCH(const QString, to);
    QFETCH(const QByteArray, expected);
    TestRepository repository;
    setUp(repository, u"file"_s, before, after, action);
    AppDriver app({repository.path()});
    showFile(app, action == Qt::Key_U ? stagedList : unstagedList, u"file"_s);

    select(app, from, to);
    act(app, action);
    QTRY_COMPARE(result(repository, u"file"_s, action), expected);
    if (action != Qt::Key_R) {
        QCOMPARE(onDisk(repository, u"file"_s), after);
    }
}

APP_TEST_MAIN(TestLineSelections)
#include "test_lineselections.moc"
