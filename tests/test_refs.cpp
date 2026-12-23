#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <QAbstractItemView>
#include <QApplication>

using namespace Qt::StringLiterals;

namespace
{
/// The ref labels on a commit as a screen reader announces them: everything before the subject.
QString labels(const AppDriver &app, const QString &subject)
{
    const auto *grid = app.find<QAbstractItemView>(u"revisionGrid"_s);
    const qsizetype row = app.subjects().indexOf(subject);
    if (!grid || row < 0) {
        return u"no such commit"_s;
    }
    for (int column = 0; column < grid->model()->columnCount(); ++column) {
        if (grid->model()->headerData(column, Qt::Horizontal).toString() == u"Message"_s) {
            const QString text = grid->model()->index(row, column).data(Qt::AccessibleTextRole).toString();
            return text.endsWith(subject) ? text.chopped(subject.size()).trimmed() : text;
        }
    }
    return u"no Message column"_s;
}

/// Creates a bare repository, adds it as a remote and pushes main and all tags to it.
void addRemote(const TestRepository &repository, const QString &name)
{
    const QString path = newTemporaryDirectory() + u"/remote.git"_s;
    repository.git({u"init"_s, u"--quiet"_s, u"--bare"_s, path});
    repository.git({u"remote"_s, u"add"_s, name, path});
    repository.git({u"push"_s, u"--quiet"_s, name, u"main"_s});
}
}

class TestRefs : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void commitsCarryLabels();
    void detachedHeadMarksNoBranchAsCurrent();
    void refreshMovesLabels();
};

void TestRefs::commitsCarryLabels()
{
    const TestRepository repository = Fixtures::linear();
    addRemote(repository, u"origin"_s);
    repository.git({u"remote"_s, u"set-head"_s, u"origin"_s, u"main"_s});
    repository.git({u"branch"_s, u"topic/one"_s});
    repository.git({u"tag"_s, u"light"_s, u"HEAD~1"_s});
    repository.git({u"tag"_s, u"-m"_s, u"Annotated"_s, u"v1.0"_s, u"HEAD~1"_s});
    // The same short name as a branch, which makes Git's own abbreviations longer.
    repository.git({u"tag"_s, u"main"_s, u"HEAD~2"_s});

    AppDriver app({repository.path()});

    QTRY_COMPARE(labels(app, u"Commit 3"_s), u"[current branch main] [branch topic/one] [remote branch origin/main]"_s);
    QCOMPARE(labels(app, u"Commit 2"_s), u"[tag light] [tag v1.0]"_s);
    QCOMPARE(labels(app, u"Commit 1"_s), u"[tag main]"_s);
}

void TestRefs::detachedHeadMarksNoBranchAsCurrent()
{
    const TestRepository repository = Fixtures::detachedHead();

    AppDriver app({repository.path()});

    QTRY_COMPARE(labels(app, u"Commit 3"_s), u"[branch main]"_s);
}

void TestRefs::refreshMovesLabels()
{
    const TestRepository repository = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(labels(app, u"Commit 3"_s), u"[current branch main]"_s);

    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s, u"HEAD~1"_s});
    app.press(Qt::Key_F5);

    QTRY_COMPARE(labels(app, u"Commit 2"_s), u"[current branch other]"_s);
    QCOMPARE(labels(app, u"Commit 3"_s), u"[branch main]"_s);
}

APP_TEST_MAIN(TestRefs)
#include "test_refs.moc"
