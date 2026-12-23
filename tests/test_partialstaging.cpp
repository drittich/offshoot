#include "partialstaging.h"

#include "app/application.h"
#include "app/commandregistry.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

class TestPartialStaging : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void stagesSelectedLines();
    void hunkAtTheCursor();
    void selectionCountsLinesWithSelectedText();
    void newFiles();
    void unstagesPartOfANewFile();
    void discardsPartOfANewFile();
    void deletedFiles();
    void unstagesAndDiscardsPartOfADeletedFile();
    void renameAndModeStayStaged();
    void refusesWhenTheFileChanged();
    void refusesDiscardWhenTheFileChangedWhileAsking();
    void secondKeyPressWaitsForTheNewDiff();
    void unavailableWhileWhitespaceIsIgnored();
    void worksWithAnyAmountOfContext();
    void refusesWhenLinesMatchDifferently();
    void userSettingsDoNotMatter();
    void unusualNames_data();
    void unusualNames();
    void offersOnlyWhatApplies();
    void lettersAreTypedInTheSearchField();
    void discardNamesWhatIsLost();
    void discardsFiles();
    void discardingFilesNeedsConsent();
    void discardRefusesChangedFiles();
    void discardNeverDeletesWhatIsInTheWay();
};

void TestPartialStaging::stagesSelectedLines()
{
    TestRepository repository;
    repository.write(u"file"_s, "one\ntwo\nthree\n");
    repository.commit(u"First"_s);
    repository.write(u"file"_s, "one\nTWO\nthree\nfour\nfive\n");
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);

    select(app, u"+four"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "one\ntwo\nthree\nfour\n");
    QCOMPARE(onDisk(repository, u"file"_s), "one\nTWO\nthree\nfour\nfive\n");
    // Only the rest is still to be staged, and the reader keeps their place.
    QTRY_COMPARE(changes(app), QStringList({u"-two"_s, u"+TWO"_s, u"+five"_s}));
    QCOMPARE(files(app, stagedList), QStringList{u"file, modified"_s});

    select(app, u"-two"_s, u"+TWO"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "one\nTWO\nthree\nfour\n");
}

void TestPartialStaging::hunkAtTheCursor()
{
    TestRepository repository;
    const QByteArray before = "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n";
    const QByteArray after = "one\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\nfourteen\nfifteen\n";
    const QByteArray onlySecond = "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\nfourteen\nfifteen\n";
    setUp(repository, u"file"_s, before, after, Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);

    // On a line that didn't change. Only the lines of a selection could be staged there, not this one.
    select(app, u" 12"_s);
    QCOMPARE(offered(app), QStringList({u"Stage Hunk"_s, u"Discard Hunk…"_s}));
    app.press(Qt::Key_S);
    app.press(Qt::SHIFT | Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), onlySecond);
    QTRY_COMPARE(changes(app), QStringList({u"-1"_s, u"+one"_s}));

    showFile(app, stagedList, u"file"_s);
    QTRY_COMPARE(changes(app).size(), 3);
    select(app, u"+fifteen"_s);
    app.press(Qt::SHIFT | Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"file"_s), before);
    QCOMPARE(onDisk(repository, u"file"_s), after);

    showFile(app, unstagedList, u"file"_s);
    QTRY_COMPARE(changes(app).size(), 5);
    select(app, u"-1"_s);
    app.press(Qt::SHIFT | Qt::Key_R);
    QTRY_VERIFY(app.confirmation().contains(u"Discard 2 changed lines in “file”?"_s));
    confirm(app);
    QTRY_COMPARE(onDisk(repository, u"file"_s), onlySecond);
    QCOMPARE(inIndex(repository, u"file"_s), before);
}

void TestPartialStaging::selectionCountsLinesWithSelectedText()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "0\n", "0\na\nb\nc\nd\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);

    // This selects one line, and leaves the cursor at the start of the next.
    select(app, u"+b"_s);
    app.press(Qt::SHIFT | Qt::Key_Down);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "0\nb\n");

    // Part of a line stands for all of it.
    QTRY_COMPARE(changes(app), QStringList({u"+a"_s, u"+c"_s, u"+d"_s}));
    select(app, u"+c"_s);
    app.press(Qt::Key_Right);
    app.press(Qt::SHIFT | Qt::Key_Down);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "0\nb\nc\nd\n");
}

void TestPartialStaging::newFiles()
{
    TestRepository repository;
    repository.commit(u"First"_s);
    const QStringList names{u"part"_s, u"whole"_s, u"intended"_s};
    for (const QString &name : names) {
        repository.write(name, "a\nb\nc");
        QFile::setPermissions(repository.path(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    repository.git({u"add"_s, u"--intent-to-add"_s, u"intended"_s});
    AppDriver app({repository.path()});

    showFile(app, unstagedList, u"part"_s);
    select(app, u"+b"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"part"_s), "b\n");
    QTRY_COMPARE(changes(app), QStringList({u"+a"_s, u"+c"_s}));
    select(app, u"+c"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"part"_s), "b\nc");

    showFile(app, unstagedList, u"whole"_s);
    select(app, u"+a"_s);
    app.press(Qt::SHIFT | Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"whole"_s), "a\nb\nc");

    showFile(app, unstagedList, u"intended"_s);
    select(app, u"+a"_s, u"+b"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"intended"_s), "a\nb\n");
    QCOMPARE(status(repository), u"AM intended\nAM part\nA  whole"_s);
    QCOMPARE(repository.git({u"ls-files"_s, u"--stage"_s, u"intended"_s, u"part"_s, u"whole"_s}).count(u"100755"_s), 3);
}

void TestPartialStaging::unstagesPartOfANewFile()
{
    TestRepository repository;
    repository.commit(u"First"_s);
    repository.write(u"new"_s, "a\nb\nc\n");
    repository.git({u"add"_s, u"new"_s});
    AppDriver app({repository.path()});
    showFile(app, stagedList, u"new"_s);

    select(app, u"+b"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"new"_s), "a\nc\n");
    QTRY_COMPARE(changes(app), QStringList({u"+a"_s, u"+c"_s}));
    select(app, u"+a"_s, u"+c"_s);
    app.press(Qt::Key_U);
    // Without any of its lines, it isn't a new file any more, rather than an empty one.
    QTRY_COMPARE(status(repository), u"?? new"_s);
    QCOMPARE(onDisk(repository, u"new"_s), "a\nb\nc\n");
}

void TestPartialStaging::discardsPartOfANewFile()
{
    TestRepository repository;
    repository.commit(u"First"_s);
    repository.write(u"folder/new"_s, "a\nb\nc\n");
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"folder/new"_s);

    select(app, u"+b"_s);
    app.press(Qt::Key_R);
    QTRY_VERIFY(app.shows(u"confirmation"_s));
    QVERIFY(!app.confirmation().contains(u"the file will be deleted"_s));
    confirm(app);
    QTRY_COMPARE(onDisk(repository, u"folder/new"_s), "a\nc\n");
    QTRY_COMPARE(changes(app), QStringList({u"+a"_s, u"+c"_s}));

    select(app, u"+a"_s, u"+c"_s);
    app.press(Qt::Key_R);
    QTRY_VERIFY(app.confirmation().contains(u"the file will be deleted"_s));
    confirm(app);
    QTRY_COMPARE(status(repository), QString());
    QCOMPARE(onDisk(repository, u"folder/new"_s), "missing");
}

void TestPartialStaging::deletedFiles()
{
    TestRepository repository;
    repository.write(u"part"_s, "a\nb\nc");
    repository.write(u"whole"_s, "a\nb\nc");
    repository.commit(u"First"_s);
    QFile::remove(repository.path(u"part"_s));
    QFile::remove(repository.path(u"whole"_s));
    AppDriver app({repository.path()});

    showFile(app, unstagedList, u"part"_s);
    select(app, u"-b"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"part"_s), "a\nc");
    QCOMPARE(status(repository), u"MD part\n D whole"_s);

    showFile(app, unstagedList, u"whole"_s);
    select(app, u"-a"_s, u"-c"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(status(repository), u"MD part\nD  whole"_s);
}

void TestPartialStaging::unstagesAndDiscardsPartOfADeletedFile()
{
    TestRepository repository;
    const QStringList names{u"staged"_s, u"staged whole"_s, u"unstaged"_s, u"unstaged whole"_s};
    for (const QString &name : names) {
        repository.write(name, "a\nb\nc");
        QFile::setPermissions(repository.path(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    repository.commit(u"First"_s);
    repository.git({u"rm"_s, u"--quiet"_s, u"staged"_s, u"staged whole"_s});
    QFile::remove(repository.path(u"unstaged"_s));
    QFile::remove(repository.path(u"unstaged whole"_s));
    AppDriver app({repository.path()});

    showFile(app, stagedList, u"staged"_s);
    select(app, u"-b"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"staged"_s), "b\n");
    showFile(app, stagedList, u"staged whole"_s);
    select(app, u"-b"_s);
    app.press(Qt::SHIFT | Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"staged whole"_s), "a\nb\nc");
    QCOMPARE(repository.git({u"ls-files"_s, u"--stage"_s, u"staged"_s, u"staged whole"_s}).count(u"100755"_s), 2);

    showFile(app, unstagedList, u"unstaged"_s);
    select(app, u"-c"_s);
    act(app, Qt::Key_R);
    QTRY_COMPARE(onDisk(repository, u"unstaged"_s), "c");
    showFile(app, unstagedList, u"unstaged whole"_s);
    select(app, u"-a"_s, u"-c"_s);
    act(app, Qt::Key_R);
    QTRY_COMPARE(onDisk(repository, u"unstaged whole"_s), "a\nb\nc");
    QCOMPARE(status(repository), u"MD staged\n D \"staged whole\"\n M unstaged"_s);
}

void TestPartialStaging::renameAndModeStayStaged()
{
    TestRepository repository;
    repository.write(u"old"_s, "1\n2\n3\n4\n5\n6\n7\n8\n9\n");
    repository.commit(u"First"_s);
    repository.git({u"mv"_s, u"old"_s, u"new"_s});
    repository.write(u"new"_s, "1\n2\n3\n4\n5\n6\n7\n8\nnine\n");
    QFile::setPermissions(repository.path(u"new"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    repository.git({u"add"_s, u"new"_s});
    AppDriver app({repository.path()});
    showFile(app, stagedList, u"old → new"_s);

    select(app, u"-9"_s, u"+nine"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, u"new"_s), "1\n2\n3\n4\n5\n6\n7\n8\n9\n");
    QCOMPARE(status(repository), u"RM old -> new"_s);
    QVERIFY(repository.git({u"ls-files"_s, u"--stage"_s, u"new"_s}).startsWith(u"100755"_s));

    // Nor does staging lines stage a new mode.
    repository.git({u"reset"_s, u"--quiet"_s, u"--hard"_s});
    repository.write(u"old"_s, "1\n2\n3\n4\n5\n6\n7\n8\nnine\n");
    QFile::setPermissions(repository.path(u"old"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    app.press(Qt::Key_F5);
    showFile(app, unstagedList, u"old"_s);
    select(app, u"-9"_s, u"+nine"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"old"_s), "1\n2\n3\n4\n5\n6\n7\n8\nnine\n");
    QVERIFY(repository.git({u"ls-files"_s, u"--stage"_s, u"old"_s}).startsWith(u"100644"_s));
}

void TestPartialStaging::refusesWhenTheFileChanged()
{
    // The same block twice, so that an outdated patch would still find a place, but the wrong one.
    const QByteArray block = "{\nx\ny\nz\n}\n";
    const QByteArray changed = "{\nx\nY\nz\n}\n";
    TestRepository repository;
    setUp(repository, u"file"_s, block + block, block + changed, Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"-y"_s, u"+Y"_s);

    // On disk.
    repository.write(u"file"_s, "new\n" + changed + block);
    app.press(Qt::Key_S);
    expectFailure(app, u"has changed since its diff was shown"_s);
    QCOMPARE(inIndex(repository, u"file"_s), block + block);
    QTRY_COMPARE(changes(app), QStringList({u"+new"_s, u"-y"_s, u"+Y"_s}));

    // In the index.
    select(app, u"-y"_s, u"+Y"_s);
    repository.write(u"other"_s, block + block + "end\n");
    const QString blob = repository.git({u"hash-object"_s, u"-w"_s, u"other"_s});
    repository.git({u"update-index"_s, u"--cacheinfo"_s, u"100644,"_s + blob + u",file"_s});
    app.press(Qt::Key_S);
    expectFailure(app, u"has changed since its diff was shown"_s);
    QCOMPARE(inIndex(repository, u"file"_s), block + block + "end\n");
    QTRY_VERIFY(changes(app).contains(u"-end"_s));

    // The diff is up to date again.
    select(app, u"+new"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "new\n" + block + block + "end\n");

    // Outside of the lines that are shown, when unstaging.
    showFile(app, stagedList, u"file"_s);
    QTRY_COMPARE(changes(app), QStringList({u"+new"_s, u"+end"_s}));
    select(app, u"+new"_s);
    repository.git({u"add"_s, u"file"_s});
    app.press(Qt::Key_U);
    expectFailure(app, u"has changed since its diff was shown"_s);
    QCOMPARE(inIndex(repository, u"file"_s), "new\n" + changed + block);
}

void TestPartialStaging::refusesDiscardWhenTheFileChangedWhileAsking()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "a\nb\nc\n", Qt::Key_R);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+b"_s);
    app.press(Qt::Key_R);
    QTRY_VERIFY(app.shows(u"confirmation"_s));
    repository.write(u"file"_s, "a\nb\nc\nprecious\n");
    confirm(app);
    expectFailure(app, u"has changed since its diff was shown"_s);
    QCOMPARE(onDisk(repository, u"file"_s), "a\nb\nc\nprecious\n");
    QTRY_COMPARE(changes(app), QStringList({u"+b"_s, u"+c"_s, u"+precious"_s}));
}

void TestPartialStaging::secondKeyPressWaitsForTheNewDiff()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "a\nb\nc\nd\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+b"_s);
    for (int i = 0; i < 20; ++i) {
        app.press(Qt::Key_S);
    }
    QTRY_COMPARE(changes(app), QStringList({u"+c"_s, u"+d"_s}));
    QVERIFY(!app.shows(u"failureDialog"_s));
    QCOMPARE(inIndex(repository, u"file"_s), "a\nb\n");
}

void TestPartialStaging::unavailableWhileWhitespaceIsIgnored()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\nb\n", " a\nB\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+B"_s);
    QCOMPARE(offered(app), QStringList({u"Stage Lines"_s, u"Discard Lines…"_s, u"Stage Hunk"_s, u"Discard Hunk…"_s}));

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    QTRY_COMPARE(changes(app), QStringList({u"-b"_s, u"+B"_s}));
    select(app, u"+B"_s);
    QCOMPARE(offered(app), QStringList());
    for (const Qt::Key key : {Qt::Key_S, Qt::Key_R}) {
        app.press(key);
        app.press(Qt::SHIFT | key);
    }
    QVERIFY(!app.shows(u"confirmation"_s));
    QCOMPARE(inIndex(repository, u"file"_s), "a\nb\n");

    app.press(Qt::CTRL | Qt::SHIFT | Qt::Key_W);
    app.press(Qt::Key_S); // The incomplete diff is still shown.
    QTRY_COMPARE(changes(app).size(), 4);
    QCOMPARE(inIndex(repository, u"file"_s), "a\nb\n");
    select(app, u"+B"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "a\nb\nB\n");
}

void TestPartialStaging::worksWithAnyAmountOfContext()
{
    TestRepository repository;
    // Without context, only the line numbers would say which of these is meant.
    setUp(repository, u"file"_s, "x\nx\nx\nx\nx\nx\nx\nx\n", "x\n1\nx\nx\n2\nx\nx\nx\n3\nx\nx\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);

    select(app, u"+2"_s);
    for (int i = 0; i < 3; ++i) {
        app.press(Qt::CTRL | Qt::Key_Minus);
    }
    QTRY_VERIFY(!hunks(app).contains(u" x"_s));
    select(app, u"+2"_s);
    app.press(Qt::SHIFT | Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "x\nx\nx\n2\nx\nx\nx\nx\nx\n");
    QTRY_COMPARE(changes(app), QStringList({u"+1"_s, u"+3"_s}));

    app.press(Qt::CTRL | Qt::Key_E);
    QTRY_COMPARE(hunks(app).size(), 12);
    select(app, u"+3"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "x\nx\nx\n2\nx\nx\nx\n3\nx\nx\n");
}

void TestPartialStaging::refusesWhenLinesMatchDifferently()
{
    // Without context, Git leaves out the end of a file that is the same, and so finds the added line further up.
    TestRepository repository;
    const QByteArray before = QByteArray("same\n").repeated(1000);
    setUp(repository, u"file"_s, before, before + "same\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    const QString heading = hunks(app).first();
    app.press(Qt::CTRL | Qt::Key_2);
    for (int i = 0; i < 3; ++i) {
        app.press(Qt::CTRL | Qt::Key_Minus);
    }
    QTRY_COMPARE(hunks(app).size(), 2);
    QVERIFY(!hunks(app).first().contains(u"+1001 "_s));

    select(app, u"+same"_s);
    app.press(Qt::Key_S);
    expectFailure(app, u"Show more context"_s);
    QCOMPARE(inIndex(repository, u"file"_s), before);
}

void TestPartialStaging::userSettingsDoNotMatter()
{
    TestRepository repository;
    for (const auto &[name, value] : {std::pair(u"apply.whitespace"_s, u"fix"_s),
                                      std::pair(u"apply.ignoreWhitespace"_s, u"change"_s),
                                      std::pair(u"core.whitespace"_s, u"trailing-space,space-before-tab,tab-in-indent"_s),
                                      std::pair(u"diff.noprefix"_s, u"true"_s),
                                      std::pair(u"diff.mnemonicPrefix"_s, u"true"_s),
                                      std::pair(u"diff.suppressBlankEmpty"_s, u"true"_s),
                                      std::pair(u"diff.interHunkContext"_s, u"5"_s),
                                      std::pair(u"diff.external"_s, u"false"_s),
                                      std::pair(u"diff.upper.textconv"_s, u"tr a-z A-Z <"_s),
                                      std::pair(u"color.ui"_s, u"always"_s)}) {
        repository.git({u"config"_s, name, value});
    }
    repository.write(u".gitattributes"_s, "* diff=upper\n");
    const QByteArray before = "a\n\nb\n";
    setUp(repository, u"file"_s, before, "a\n\n \t x  \ny \nb\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+ \t x  "_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "a\n\n \t x  \nb\n");
    QTRY_COMPARE(changes(app), QStringList{u"+y "_s});

    // With this, Git converts line endings between the index and the disk.
    repository.git({u"config"_s, u"core.autocrlf"_s, u"true"_s});
    repository.write(u"file"_s, "a\r\n\r\n \t x  \r\nb\r\nc\r\nd\r\n");
    app.press(Qt::Key_F5);
    QTRY_COMPARE(changes(app), QStringList({u"+c"_s, u"+d"_s}));
    select(app, u"+c"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "a\n\n \t x  \nb\nc\n");
    QTRY_COMPARE(changes(app), QStringList{u"+d"_s});
    select(app, u"+d"_s);
    act(app, Qt::Key_R);
    QTRY_COMPARE(onDisk(repository, u"file"_s), "a\r\n\r\n \t x  \r\nb\r\nc\r\n");
}

void TestPartialStaging::unusualNames_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("dash") << u"-"_s;
    QTest::newRow("option") << u"--cached"_s;
    QTest::newRow("quotes and spaces") << u" a \"b\" \\c "_s;
    QTest::newRow("wildcards") << u":(glob)[a]*?"_s;
    QTest::newRow("not ASCII") << u"Grüße/日本"_s;
    QTest::newRow("tab") << u"a\tb"_s;
}

void TestPartialStaging::unusualNames()
{
    QFETCH(const QString, name);
    TestRepository repository;
    repository.write(u"a"_s, "decoy\n");
    repository.commit(u"First"_s);
    repository.write(name, "1\n2\n3\n");
    AppDriver app({repository.path()});
    QTRY_VERIFY(!app.workingRows().isEmpty());
    app.press(Qt::CTRL | Qt::Key_Space);
    QTRY_VERIFY(!changes(app).isEmpty());

    // New, then changed: these are different kinds of patches.
    select(app, u"+1"_s, u"+2"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(changes(app), QStringList{u"+3"_s});
    QCOMPARE(inIndex(repository, name), "1\n2\n");
    select(app, u"+3"_s);
    app.press(Qt::Key_S);
    QTRY_COMPARE(inIndex(repository, name), "1\n2\n3\n");
    QTRY_COMPARE(changes(app).size(), 3);
    select(app, u"+2"_s);
    app.press(Qt::Key_U);
    QTRY_COMPARE(inIndex(repository, name), "1\n3\n");
    QCOMPARE(onDisk(repository, name), "1\n2\n3\n");
}

void TestPartialStaging::offersOnlyWhatApplies()
{
    TestRepository repository;
    repository.write(u"both"_s, "base\n");
    repository.write(u"file"_s, "a\n");
    repository.git({u"add"_s, u"--all"_s});
    repository.commit(u"Base"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"--create"_s, u"other"_s});
    repository.write(u"both"_s, "theirs\n");
    repository.commit(u"Theirs"_s);
    repository.git({u"switch"_s, u"--quiet"_s, u"main"_s});
    repository.write(u"both"_s, "ours\n");
    repository.commit(u"Ours"_s);
    repository.git({u"-c"_s, u"alias.try=!git merge --quiet other >/dev/null || true"_s, u"try"_s});
    repository.write(u"file"_s, "a\nb\n");
    repository.git({u"add"_s, u"file"_s});
    repository.write(u"file"_s, "a\nb\nc\n");
    QFile::link(u"file"_s, repository.path(u"link"_s));
    AppDriver app({repository.path()});

    showFile(app, unstagedList, u"file"_s);
    app.press(Qt::CTRL | Qt::Key_2);
    app.press(Qt::CTRL | Qt::Key_Home);
    QCOMPARE(offered(app), QStringList()); // Above the first hunk.
    // A click with the right button says which line is meant.
    openMenuOn(app, u"+c"_s);
    QCOMPARE(app.enabledEntries(u"viewerMenu"_s).first(4), QStringList({u"Stage Lines"_s, u"Discard Lines…"_s, u"Stage Hunk"_s, u"Discard Hunk…"_s}));
    closeMenu(app);
    openMenuOn(app, u" a"_s);
    QCOMPARE(app.enabledEntries(u"viewerMenu"_s).first(2), QStringList({u"Stage Hunk"_s, u"Discard Hunk…"_s}));
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"viewerMenu"_s)));
    app.choose(u"viewerMenu"_s, u"Stage Hunk"_s);
    QTRY_COMPARE(inIndex(repository, u"file"_s), "a\nb\nc\n");

    app.find(u"commitWindow"_s)->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(app.find(u"commitWindow"_s)));
    showFile(app, stagedList, u"file"_s);
    QTRY_COMPARE(changes(app).size(), 2);
    select(app, u"+b"_s);
    QCOMPARE(offered(app), QStringList({u"Unstage Lines"_s, u"Unstage Hunk"_s}));

    showFile(app, unstagedList, u"both"_s);
    app.press(Qt::CTRL | Qt::Key_2);
    app.press(Qt::CTRL | Qt::Key_End);
    QCOMPARE(offered(app), QStringList());
    showFile(app, unstagedList, u"link"_s);
    select(app, u"+file"_s);
    QCOMPARE(offered(app), QStringList());
}

void TestPartialStaging::lettersAreTypedInTheSearchField()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "a\nsurf\n", Qt::Key_S);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    select(app, u"+surf"_s);
    app.press(Qt::CTRL | Qt::Key_F);
    auto *field = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    QVERIFY(field);
    field->clear();
    for (const Qt::Key key : {Qt::Key_S, Qt::Key_U, Qt::Key_R}) {
        app.press(key);
    }
    QCOMPARE(field->text(), u"sur"_s);
    QVERIFY(!app.shows(u"confirmation"_s));
    QCOMPARE(inIndex(repository, u"file"_s), "a\n");
}

void TestPartialStaging::discardNamesWhatIsLost()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "old\n", "new one\nnew two\n", Qt::Key_R);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Escape}) {
        select(app, u"-old"_s, u"+new two"_s);
        app.press(Qt::Key_R);
        QTRY_VERIFY(app.shows(u"confirmation"_s));
        for (const QString &text : {u"Discard 3 changed lines in “file”?"_s, u"2 added lines will be deleted"_s, u"1 removed line will be put back"_s, u"• -old"_s, u"• +new one"_s, u"• +new two"_s}) {
            QVERIFY2(app.confirmation().contains(text), qPrintable(app.confirmation()));
        }
        app.press(key);
        returnToCommitWindow(app);
        QVERIFY(app.window()->commands()->areChangesAllowed()); // Nothing has started.
        QCOMPARE(onDisk(repository, u"file"_s), "new one\nnew two\n");
    }
}

void TestPartialStaging::discardsFiles()
{
    TestRepository repository;
    for (const QString &name : {u"changed"_s, u"deleted"_s, u"becomes folder"_s, u"folder/becomes file"_s, u"staged too"_s, u"kept"_s}) {
        repository.write(name, "committed\r\n");
    }
    repository.commit(u"First"_s);
    repository.write(u"staged too"_s, "staged\n");
    repository.git({u"add"_s, u"staged too"_s});
    for (const QString &name : {u"changed"_s, u"staged too"_s, u"kept"_s, u"new/in a folder"_s, u"new too"_s}) {
        repository.write(name, "unstaged\n");
    }
    for (const QString &name : {u"deleted"_s, u"becomes folder"_s, u"folder/becomes file"_s}) {
        QFile::remove(repository.path(name));
    }
    QDir().rmdir(repository.path(u"folder"_s));
    repository.write(u"folder"_s, "now a file\n");
    repository.write(u"becomes folder/file"_s, "in a folder\n");
    repository.write(u"intended"_s, "intended\n");
    repository.git({u"add"_s, u"--intent-to-add"_s, u"intended"_s});
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"changed"_s);
    QCOMPARE(files(app, unstagedList).size(), 11);

    // One file, by its context menu's key.
    app.press(Qt::Key_R);
    QTRY_VERIFY(app.confirmation().startsWith(u"Discard the unstaged changes to “changed”?"_s));
    confirm(app);
    QTRY_COMPARE(files(app, unstagedList).size(), 10);
    QCOMPARE(onDisk(repository, u"changed"_s), "committed\r\n");

    // All others but one.
    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_A);
    clickFile(app, unstagedList, u"kept"_s, Qt::ControlModifier);
    app.press(Qt::Key_R);
    QTRY_VERIFY(app.shows(u"confirmation"_s));
    for (const QString &text : {u"Discard the unstaged changes to 9 files?"_s, u"5 files that Git has no copy of will be deleted."_s, u"new too (will be deleted)"_s, u"deleted (will be put back)"_s, u"• staged too"_s}) {
        QVERIFY2(app.confirmation().contains(text), qPrintable(app.confirmation()));
    }
    confirm(app);
    QTRY_COMPARE(files(app, unstagedList), QStringList{u"kept, modified"_s});
    QCOMPARE(status(repository), u" M kept\nM  \"staged too\""_s);
    QCOMPARE(onDisk(repository, u"staged too"_s), "staged\n");
    QCOMPARE(onDisk(repository, u"becomes folder"_s), "committed\r\n");
    QCOMPARE(onDisk(repository, u"folder/becomes file"_s), "committed\r\n");
    QVERIFY(!QFile::exists(repository.path(u"new"_s)));
}

void TestPartialStaging::discardingFilesNeedsConsent()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "b\n", Qt::Key_R);
    repository.write(u"new"_s, "new\n");
    TestRepository::at(repository.path()).git({u"init"_s, u"--quiet"_s, u"nested"_s});
    repository.write(u"nested/file"_s, "inside\n");
    const QString before = status(repository);
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Escape}) {
        app.press(Qt::CTRL | Qt::Key_1);
        clickFile(app, unstagedList, u"file"_s);
        clickFile(app, unstagedList, u"new"_s, Qt::ControlModifier);
        app.press(Qt::Key_R);
        QTRY_VERIFY(app.shows(u"confirmation"_s));
        app.press(key);
        returnToCommitWindow(app);
        QVERIFY(app.window()->commands()->areChangesAllowed()); // Nothing has started.
        QCOMPARE(status(repository), before);
        QCOMPARE(onDisk(repository, u"new"_s), "new\n");
    }

    // A repository inside this one is never deleted.
    app.press(Qt::CTRL | Qt::Key_1);
    app.press(Qt::CTRL | Qt::Key_A);
    app.press(Qt::Key_R);
    QVERIFY(!app.shows(u"confirmation"_s));
}

void TestPartialStaging::discardRefusesChangedFiles()
{
    TestRepository repository;
    setUp(repository, u"file"_s, "a\n", "b\n", Qt::Key_R);
    repository.write(u"new"_s, "1\n");
    AppDriver app({repository.path()});
    showFile(app, unstagedList, u"file"_s);
    clickFile(app, unstagedList, u"new"_s, Qt::ControlModifier);
    QTRY_COMPARE(changes(app), QStringList{u"+1"_s});

    // Of the same size, and before the user is even asked.
    repository.write(u"new"_s, "2\n");
    app.press(Qt::Key_R);
    confirm(app);
    expectFailure(app, u"new has changed since it was shown"_s);
    QCOMPARE(onDisk(repository, u"file"_s), "b\n");
    QCOMPARE(onDisk(repository, u"new"_s), "2\n");
    QTRY_COMPARE(changes(app), QStringList{u"+2"_s});

    app.press(Qt::Key_R);
    confirm(app);
    QTRY_COMPARE(status(repository), QString());
}

void TestPartialStaging::discardNeverDeletesWhatIsInTheWay()
{
    TestRepository repository;
    repository.write(u"becomes folder"_s, "file\n");
    repository.write(u"folder/file"_s, "file\n");
    repository.commit(u"First"_s);
    QFile::remove(repository.path(u"becomes folder"_s));
    repository.write(u"becomes folder/precious"_s, "precious\n");
    QFile::remove(repository.path(u"folder/file"_s));
    QDir().rmdir(repository.path(u"folder"_s));
    repository.write(u"folder"_s, "precious\n");
    AppDriver app({repository.path()});

    showFile(app, unstagedList, u"becomes folder"_s);
    app.press(Qt::Key_R);
    confirm(app);
    expectFailure(app, u"becomes folder is in its place"_s);
    QCOMPARE(onDisk(repository, u"becomes folder/precious"_s), "precious\n");

    showFile(app, unstagedList, u"folder/file"_s);
    app.press(Qt::Key_R);
    confirm(app);
    expectFailure(app, u"folder is in its place"_s);
    QCOMPARE(onDisk(repository, u"folder"_s), "precious\n");

    // Nor do the commands for lines.
    showFile(app, unstagedList, u"becomes folder"_s);
    select(app, u"-file"_s);
    act(app, Qt::Key_R);
    QTRY_VERIFY(app.shows(u"failureDialog"_s));
    QCOMPARE(onDisk(repository, u"becomes folder/precious"_s), "precious\n");
}

APP_TEST_MAIN(TestPartialStaging)
#include "test_partialstaging.moc"
