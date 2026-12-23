#include "app/application.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDateEdit>
#include <QDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QMap>
#include <QToolButton>
#include <QTreeView>

using namespace Qt::StringLiterals;

namespace
{
/// What the notice above the commits says about the filter, or empty when there is none.
QString filterNotice(const AppDriver &app)
{
    const auto *notice = app.find<KMessageWidget>(u"filterNotice"_s);
    return notice ? notice->text() : QString();
}

void clickButton(const AppDriver &app, const QString &banner, const QString &text)
{
    const auto *widget = app.find(banner);
    QVERIFY2(widget, qPrintable(banner));
    const auto buttons = widget->findChildren<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (button->isVisible() && KLocalizedString::removeAcceleratorMarker(button->text()) == text) {
            QTest::mouseClick(button, Qt::LeftButton);
            return;
        }
    }
    QFAIL(qPrintable(u"There is no button "_s + text));
}

/// What a screen reader says about a commit's place in the graph.
QString describeGraph(const AppDriver &app, const QString &subject)
{
    const auto *grid = app.find<QAbstractItemView>(u"revisionGrid"_s);
    const int row = app.subjects().indexOf(subject);
    return grid && row >= 0 ? grid->model()->index(row, 0).data(Qt::AccessibleDescriptionRole).toString() : QString();
}

/// The ref labels on a commit, as a screen reader announces them before the subject.
QString labels(const AppDriver &app, const QString &subject)
{
    const auto *grid = app.find<QAbstractItemView>(u"revisionGrid"_s);
    const int row = app.subjects().indexOf(subject);
    if (!grid || row < 0) {
        return u"no such commit"_s;
    }
    const QString text = grid->model()->index(row, 0).data(Qt::AccessibleTextRole).toString();
    return text.endsWith(subject) ? text.chopped(subject.size()).trimmed() : text;
}

/// main and feature/one from a base, a remote branch origin/feature/two, and a tag that no branch leads to.
TestRepository branched()
{
    TestRepository repository;
    const auto startBranch = [&repository](const QString &name) {
        repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, name, u"main"_s});
    };
    repository.commit(u"Base"_s);
    startBranch(u"feature/one"_s);
    repository.commit(u"One"_s);
    startBranch(u"temporary"_s);
    repository.commit(u"Two"_s);
    repository.git({u"update-ref"_s, u"refs/remotes/origin/feature/two"_s, u"HEAD"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"--detach"_s, u"main"_s});
    repository.commit(u"Released"_s);
    repository.git({u"tag"_s, u"v1"_s});
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.git({u"branch"_s, u"--quiet"_s, u"--delete"_s, u"--force"_s, u"temporary"_s});
    repository.commit(u"Main"_s);
    return repository;
}

QStringList sorted(QStringList list)
{
    list.sort();
    return list;
}

QDialog *openFilterDialog(const AppDriver &app)
{
    app.press(Qt::CTRL | Qt::Key_I);
    return app.find<QDialog>(u"filterDialog"_s);
}

/// Types into a field of the open filter dialog, replacing what it held.
void fill(const AppDriver &app, const QString &field, const QString &text)
{
    auto *edit = app.find<QLineEdit>(field);
    QVERIFY2(edit, qPrintable(field));
    edit->selectAll();
    QTest::keyClick(edit, Qt::Key_Delete);
    QTest::keyClicks(edit, text);
}

/// Switches on one of the filter dialog's dates and sets it.
void fillDate(const AppDriver &app, const QString &name, QDate date)
{
    auto *box = app.find<QCheckBox>(name + u"Enabled"_s);
    auto *edit = app.find<QDateEdit>(name);
    QVERIFY(box && edit);
    box->setChecked(true);
    QVERIFY(edit->isEnabled());
    edit->setDate(date);
}

/// Texts for the filter dialog, by the name of the field.
using Fields = QMap<QString, QString>;

/// Commits by two people over three days, touching two folders.
TestRepository varied()
{
    TestRepository repository;
    const auto commit = [&repository](const QString &subject, const QString &author, const QString &file, const QString &day) {
        repository.write(file, subject.toUtf8());
        repository.git({u"add"_s, u"--all"_s});
        repository.git({u"commit"_s, u"--quiet"_s, u"--author"_s, author, u"--date"_s, day + u"T12:00:00Z"_s, u"-m"_s, subject});
    };
    const QString alice = u"Alice <alice@example.com>"_s;
    const QString bob = u"Bob <bob@example.com>"_s;
    commit(u"Start"_s, alice, u"src/a[1].txt"_s, u"2024-03-01"_s);
    commit(u"Fix docs"_s, alice, u"docs/guide.txt"_s, u"2024-03-02"_s);
    commit(u"Fix code"_s, bob, u"src/a[1].txt"_s, u"2024-03-02"_s);
    commit(u"Other"_s, bob, u"src/a1.txt"_s, u"2024-03-03"_s);
    return repository;
}

/// Clicks a ref in the left panel.
void chooseRef(const AppDriver &app, const QString &name)
{
    auto *tree = app.find<QTreeView>(u"refsTree"_s);
    QVERIFY(tree);
    const auto find = [tree, name] {
        return tree->model()->match(tree->model()->index(0, 0), Qt::DisplayRole, name, 1, Qt::MatchExactly | Qt::MatchRecursive);
    };
    QTRY_VERIFY2(!find().isEmpty(), qPrintable(name));
    tree->expandAll();
    const QModelIndexList found = find();
    tree->scrollTo(found.first());
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualRect(found.first()).center());
}

/// Filters by message with the quick filter.
void quickFilter(const AppDriver &app, const QString &text)
{
    app.press(Qt::CTRL | Qt::Key_E);
    auto *field = app.find<QLineEdit>(u"quickFilter"_s);
    QVERIFY(field && field->hasFocus());
    QTest::keyClicks(field, text);
    QTest::keyClick(field, Qt::Key_Return);
}
}

class TestGridFilters : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void quickFilterNarrowsByMessage();
    void graphHasNoLinksAcrossOmittedCommits();
    void graphOfAMergeShowsOnlyTheParentsThatRemain();
    void branchCommandsChooseWhatIsShown();
    void currentBranchWithoutCommitsShowsNothing();
    void remoteBranchesAndTagsCanBeHidden();
    void filterDialogCombinesConditions_data();
    void filterDialogCombinesConditions();
    void filterDialogStartsFromTheActiveFilter();
    void clearingThePathKeepsTheRest();
    void pathOutsideTheRepositoryIsReported();
    void selectionSurvivesFiltering();
    void refOnAFilteredCommitIsExplained();
    void refOnAFilteredCommitIsExplainedAfterLoading();
    void hiddenRemoteBranchIsExplained();
    void anotherCommitIsSelectedWhenTheFilterLeavesOutTheSelectedOne();
    void filterSurvivesRefreshButNotAnotherRepository();
};

void TestGridFilters::quickFilterNarrowsByMessage()
{
    const TestRepository repository = Fixtures::merged();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects(), QStringList({u"Merge feature"_s, u"Feature work"_s, u"Main work"_s, u"Base"_s}));
    QCOMPARE(filterNotice(app), QString());

    quickFilter(app, u"WORK"_s);
    QTRY_COMPARE(app.subjects(), QStringList({u"Feature work"_s, u"Main work"_s}));
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: message contains “WORK”."_s);

    clickButton(app, u"filterNotice"_s, u"Clear Filter"_s);
    QTRY_COMPARE(app.subjects().size(), 4);
    QCOMPARE(filterNotice(app), QString());
    QCOMPARE(app.find<QLineEdit>(u"quickFilter"_s)->text(), QString());
}

void TestGridFilters::graphHasNoLinksAcrossOmittedCommits()
{
    TestRepository repository;
    repository.commit(u"Fix 1"_s);
    const QString omitted = repository.commit(u"Change 2"_s).first(7);
    const QString shown = repository.commit(u"Fix 3"_s).first(7);
    repository.commit(u"Fix 4"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);

    quickFilter(app, u"fix"_s);
    QTRY_COMPARE(app.subjects(), QStringList({u"Fix 4"_s, u"Fix 3"_s, u"Fix 1"_s}));
    QCOMPARE(describeGraph(app, u"Fix 4"_s), u"Lane 1. Parent %1 in lane 1."_s.arg(shown));
    QCOMPARE(describeGraph(app, u"Fix 3"_s), u"Lane 1. Parent %1 is not shown."_s.arg(omitted));
    // No line passes by, which would suggest a connection.
    QCOMPARE(describeGraph(app, u"Fix 1"_s), u"Lane 1. No parents."_s);
}

void TestGridFilters::graphOfAMergeShowsOnlyTheParentsThatRemain()
{
    TestRepository repository = Fixtures::merged();
    const QString mainWork = repository.id(u"HEAD^1"_s).first(7);
    const QString featureWork = repository.id(u"HEAD^2"_s).first(7);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);

    quickFilter(app, u"feature"_s);
    QTRY_COMPARE(app.subjects(), QStringList({u"Merge feature"_s, u"Feature work"_s}));
    const QString merge = describeGraph(app, u"Merge feature"_s);
    QVERIFY2(merge.contains(u"Parent %1 is not shown."_s.arg(mainWork)), qPrintable(merge));
    QVERIFY2(merge.contains(u"Parent %1 in lane "_s.arg(featureWork)), qPrintable(merge));
    QVERIFY2(!merge.contains(u"Passing"_s), qPrintable(merge));
    QVERIFY(describeGraph(app, u"Feature work"_s).endsWith(u"is not shown."_s));
}

void TestGridFilters::currentBranchWithoutCommitsShowsNothing()
{
    TestRepository repository = Fixtures::linear();
    repository.git({u"switch"_s, u"--quiet"_s, u"--orphan"_s, u"new"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 3);

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_U);
    QTRY_VERIFY(app.shows(u"noMatchesMessage"_s));
    QCOMPARE(app.subjects(), QStringList());
    QCOMPARE(app.message(), QString());

    // The grid's keys still work while it is empty.
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_A);
    QTRY_COMPARE(app.subjects().size(), 3);
}

void TestGridFilters::branchCommandsChooseWhatIsShown()
{
    const TestRepository repository = branched();
    AppDriver app({repository.path()});
    const QStringList all{u"Base"_s, u"Main"_s, u"One"_s, u"Released"_s, u"Two"_s};
    QTRY_COMPARE(sorted(app.subjects()), all);
    QVERIFY(app.menuItem(u"View"_s, u"All Branches"_s)->isChecked());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_U);
    QTRY_COMPARE(app.subjects(), QStringList({u"Main"_s, u"Base"_s}));
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: current branch only."_s);
    QVERIFY(app.menuItem(u"View"_s, u"Current Branch Only"_s)->isChecked());
    QVERIFY(!app.menuItem(u"View"_s, u"All Branches"_s)->isChecked());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_T);
    auto *dialog = app.find<QInputDialog>(u"branchFilterDialog"_s);
    QVERIFY(dialog);
    dialog->reject();
    QVERIFY(app.menuItem(u"View"_s, u"Current Branch Only"_s)->isChecked());
    QVERIFY(!app.menuItem(u"View"_s, u"Branches Matching…"_s)->isChecked());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_T);
    dialog = app.find<QInputDialog>(u"branchFilterDialog"_s);
    QVERIFY(dialog);
    dialog->setTextValue(u"feature"_s);
    dialog->accept();
    QTRY_COMPARE(sorted(app.subjects()), QStringList({u"Base"_s, u"One"_s, u"Two"_s}));
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: branches matching “feature”."_s);
    QVERIFY(app.menuItem(u"View"_s, u"Branches Matching…"_s)->isChecked());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_T);
    dialog = app.find<QInputDialog>(u"branchFilterDialog"_s);
    QVERIFY(dialog);
    QCOMPARE(dialog->textValue(), u"feature"_s);
    dialog->setTextValue(u"feature/t* main"_s);
    dialog->accept();
    QTRY_COMPARE(sorted(app.subjects()), QStringList({u"Base"_s, u"Main"_s, u"Two"_s}));

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_T);
    dialog = app.find<QInputDialog>(u"branchFilterDialog"_s);
    QVERIFY(dialog);
    dialog->setTextValue(u"nothing"_s);
    dialog->accept();
    QTRY_VERIFY(app.shows(u"noMatchesMessage"_s));
    QCOMPARE(app.subjects(), QStringList());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_A);
    QTRY_COMPARE(sorted(app.subjects()), all);
    QCOMPARE(filterNotice(app), QString());
}

void TestGridFilters::remoteBranchesAndTagsCanBeHidden()
{
    const TestRepository repository = branched();
    repository.git({u"tag"_s, u"v0"_s, u"main~1"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 5);
    QTRY_COMPARE(labels(app, u"Base"_s), u"[tag v0]"_s);

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_R);
    QTRY_COMPARE(sorted(app.subjects()), QStringList({u"Base"_s, u"Main"_s, u"One"_s, u"Released"_s}));
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: remote branches hidden."_s);
    QVERIFY(!app.menuItem(u"View"_s, u"Show Remote Branches"_s)->isChecked());

    app.press(Qt::CTRL | Qt::ALT | Qt::Key_T);
    QTRY_COMPARE(sorted(app.subjects()), QStringList({u"Base"_s, u"Main"_s, u"One"_s}));
    QCOMPARE(labels(app, u"Base"_s), QString());
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: remote branches hidden; tags hidden."_s);

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_R);
    app.press(Qt::CTRL | Qt::ALT | Qt::Key_T);
    QTRY_COMPARE(app.subjects().size(), 5);
    QCOMPARE(labels(app, u"Base"_s), u"[tag v0]"_s);
    QCOMPARE(filterNotice(app), QString());
}

void TestGridFilters::filterDialogCombinesConditions_data()
{
    QTest::addColumn<Fields>("fields");
    QTest::addColumn<QDate>("since");
    QTest::addColumn<QDate>("until");
    QTest::addColumn<QStringList>("subjects");

    const QDate second(2024, 3, 2);
    QTest::newRow("message") << Fields{{u"filterMessage"_s, u"fix"_s}} << QDate() << QDate() << QStringList{u"Fix code"_s, u"Fix docs"_s};
    QTest::newRow("author name") << Fields{{u"filterAuthor"_s, u"ALICE"_s}} << QDate() << QDate() << QStringList{u"Fix docs"_s, u"Start"_s};
    QTest::newRow("author email") << Fields{{u"filterAuthor"_s, u"bob@"_s}} << QDate() << QDate() << QStringList{u"Other"_s, u"Fix code"_s};
    QTest::newRow("folder") << Fields{{u"filterPath"_s, u"docs"_s}} << QDate() << QDate() << QStringList{u"Fix docs"_s};
    QTest::newRow("path that looks like a pattern") << Fields{{u"filterPath"_s, u"src/a[1].txt"_s}} << QDate() << QDate()
                                                    << QStringList{u"Fix code"_s, u"Start"_s};
    QTest::newRow("one day") << Fields{} << second << second << QStringList{u"Fix code"_s, u"Fix docs"_s};
    QTest::newRow("from a day") << Fields{} << second << QDate() << QStringList{u"Other"_s, u"Fix code"_s, u"Fix docs"_s};
    QTest::newRow("up to a day") << Fields{} << QDate() << second << QStringList{u"Fix code"_s, u"Fix docs"_s, u"Start"_s};
    QTest::newRow("all together") << Fields{{u"filterMessage"_s, u"fix"_s}, {u"filterAuthor"_s, u"bob"_s}, {u"filterPath"_s, u"src"_s}} << second << second
                                  << QStringList{u"Fix code"_s};
    QTest::newRow("nothing in common") << Fields{{u"filterMessage"_s, u"fix"_s}, {u"filterAuthor"_s, u"bob"_s}, {u"filterPath"_s, u"docs"_s}} << QDate()
                                       << QDate() << QStringList{};
}

void TestGridFilters::filterDialogCombinesConditions()
{
    QFETCH(const Fields, fields);
    QFETCH(const QDate, since);
    QFETCH(const QDate, until);
    QFETCH(const QStringList, subjects);

    const TestRepository repository = varied();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);

    QDialog *dialog = openFilterDialog(app);
    QVERIFY(dialog);
    for (const auto &[field, text] : fields.asKeyValueRange()) {
        fill(app, field, text);
    }
    if (since.isValid()) {
        fillDate(app, u"filterSince"_s, since);
    }
    if (until.isValid()) {
        fillDate(app, u"filterUntil"_s, until);
    }
    dialog->accept();

    if (subjects.isEmpty()) {
        QTRY_VERIFY(app.shows(u"noMatchesMessage"_s));
    }
    QTRY_COMPARE(app.subjects(), subjects);
    QVERIFY(!filterNotice(app).isEmpty());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    QTRY_COMPARE(app.subjects().size(), 4);
    QCOMPARE(filterNotice(app), QString());
}

void TestGridFilters::filterDialogStartsFromTheActiveFilter()
{
    const TestRepository repository = varied();
    const QString id = repository.id(u"HEAD~1"_s);
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);

    quickFilter(app, u"fix"_s);
    QTRY_COMPARE(app.subjects().size(), 2);

    QVERIFY(openFilterDialog(app));
    QCOMPARE(app.find<QLineEdit>(u"filterMessage"_s)->text(), u"fix"_s);
    fill(app, u"filterId"_s, id.first(9).toUpper());
    QTest::keyClick(app.find<QLineEdit>(u"filterId"_s), Qt::Key_Return);
    QTRY_COMPARE(app.subjects(), QStringList{u"Fix code"_s});
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: message contains “fix”; SHA starts with “%1”."_s.arg(id.first(9)));

    // Cancelling changes nothing.
    QDialog *dialog = openFilterDialog(app);
    QVERIFY(dialog);
    fill(app, u"filterMessage"_s, u"other"_s);
    dialog->reject();
    QCOMPARE(app.subjects(), QStringList{u"Fix code"_s});
}

void TestGridFilters::clearingThePathKeepsTheRest()
{
    const TestRepository repository = varied();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);
    QVERIFY(!app.menuItem(u"View"_s, u"Clear Path Filter"_s)->isEnabled());

    QDialog *dialog = openFilterDialog(app);
    QVERIFY(dialog);
    fill(app, u"filterMessage"_s, u"fix"_s);
    fill(app, u"filterPath"_s, u"docs/guide.txt"_s);
    dialog->accept();
    QTRY_COMPARE(app.subjects(), QStringList{u"Fix docs"_s});
    QVERIFY(app.menuItem(u"View"_s, u"Clear Path Filter"_s)->isEnabled());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_H);
    QTRY_COMPARE(app.subjects(), QStringList({u"Fix code"_s, u"Fix docs"_s}));
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: message contains “fix”."_s);
}

void TestGridFilters::pathOutsideTheRepositoryIsReported()
{
    const TestRepository repository = varied();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);

    QDialog *dialog = openFilterDialog(app);
    QVERIFY(dialog);
    fill(app, u"filterPath"_s, u"../elsewhere"_s);
    dialog->accept();
    QTRY_VERIFY(app.message().startsWith(u"The history could not be read."_s));
    QCOMPARE(app.subjects(), QStringList());

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    QTRY_COMPARE(app.subjects().size(), 4);
}

void TestGridFilters::selectionSurvivesFiltering()
{
    const TestRepository repository = varied();
    repository.git({u"tag"_s, u"docs"_s, u"HEAD~2"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);
    QTRY_VERIFY(app.shows(u"refsTree"_s));
    chooseRef(app, u"docs"_s);
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Fix docs"_s});

    quickFilter(app, u"fix"_s);
    QTRY_COMPARE(app.subjects().size(), 2);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Fix docs"_s});

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    QTRY_COMPARE(app.subjects().size(), 4);
    QCOMPARE(app.selectedSubjects(), QStringList{u"Fix docs"_s});
}

void TestGridFilters::refOnAFilteredCommitIsExplained()
{
    const TestRepository repository = varied();
    repository.git({u"tag"_s, u"start"_s, u"HEAD~3"_s});
    repository.git({u"tag"_s, u"docs"_s, u"HEAD~2"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);

    quickFilter(app, u"fix"_s);
    QTRY_COMPARE(app.subjects().size(), 2);
    const QString plain = u"Not all commits are shown. Filter: message contains “fix”."_s;
    const QString explained = u"Commit %1 is not shown because of the filter: message contains “fix”."_s.arg(repository.id(u"start"_s).first(7));
    chooseRef(app, u"start"_s);
    QTRY_COMPARE(filterNotice(app), explained);
    QCOMPARE(app.selectedSubjects(), QStringList());

    // Going to a commit that is shown ends the explanation.
    chooseRef(app, u"docs"_s);
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Fix docs"_s});
    QCOMPARE(filterNotice(app), plain);

    chooseRef(app, u"start"_s);
    QTRY_COMPARE(filterNotice(app), explained);
    clickButton(app, u"filterNotice"_s, u"Clear Filter"_s);
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Start"_s});
    QCOMPARE(app.subjects().size(), 4);
    QCOMPARE(filterNotice(app), QString());
}

void TestGridFilters::refOnAFilteredCommitIsExplainedAfterLoading()
{
    const TestRepository repository = varied();
    repository.git({u"tag"_s, u"start"_s, u"HEAD~3"_s});
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);

    chooseRef(app, u"start"_s); // Waits for the tree, so that the next click comes at once.
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Start"_s});

    // The filtered history is still being read when the ref is chosen.
    quickFilter(app, u"fix"_s);
    chooseRef(app, u"start"_s);
    QTRY_VERIFY(filterNotice(app).startsWith(u"Commit %1 is not shown"_s.arg(repository.id(u"start"_s).first(7))));
    QCOMPARE(app.subjects().size(), 2);
}

void TestGridFilters::hiddenRemoteBranchIsExplained()
{
    const TestRepository repository = branched();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 5);
    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_R);
    QTRY_COMPARE(app.subjects().size(), 4);

    chooseRef(app, u"two"_s);
    const QString id = repository.id(u"origin/feature/two"_s).first(7);
    QTRY_COMPARE(filterNotice(app), u"Commit %1 is not shown because of the filter: remote branches hidden."_s.arg(id));
    clickButton(app, u"filterNotice"_s, u"Clear Filter"_s);
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Two"_s});
}

void TestGridFilters::anotherCommitIsSelectedWhenTheFilterLeavesOutTheSelectedOne()
{
    const TestRepository repository = varied();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Other"_s});

    quickFilter(app, u"fix"_s);
    QTRY_COMPARE(app.selectedSubjects(), QStringList{u"Fix code"_s});
    // Nobody asked for the other commit, so its absence needs no explanation.
    QCOMPARE(filterNotice(app), u"Not all commits are shown. Filter: message contains “fix”."_s);
}

void TestGridFilters::filterSurvivesRefreshButNotAnotherRepository()
{
    TestRepository repository = varied();
    const TestRepository other = Fixtures::linear();
    AppDriver app({repository.path()});
    QTRY_COMPARE(app.subjects().size(), 4);
    quickFilter(app, u"fix"_s);
    QTRY_COMPARE(app.subjects().size(), 2);

    repository.commit(u"Fix more"_s);
    repository.commit(u"Unrelated"_s);
    app.press(Qt::Key_F5);
    QTRY_COMPARE(app.subjects(), QStringList({u"Fix more"_s, u"Fix code"_s, u"Fix docs"_s}));

    app.openWithPicker(other.path());
    QTRY_COMPARE(app.subjects(), QStringList({u"Commit 3"_s, u"Commit 2"_s, u"Commit 1"_s}));
    QCOMPARE(filterNotice(app), QString());
}

APP_TEST_MAIN(TestGridFilters)
#include "test_gridfilters.moc"
