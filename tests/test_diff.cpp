#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QApplication>
#include <QLineEdit>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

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

APP_TEST_MAIN(TestDiff)
#include "test_diff.moc"
