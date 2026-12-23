#include "harness/fixtures.h"

#include "harness/environment.h"

#include <utility>

TestRepository Fixtures::empty()
{
    return TestRepository();
}

TestRepository Fixtures::linear(int count)
{
    TestRepository repository;
    for (int number = 1; number <= count; ++number) {
        repository.commit(QStringLiteral("Commit %1").arg(number));
    }
    return repository;
}

TestRepository Fixtures::merged()
{
    TestRepository repository;
    repository.commit(QStringLiteral("Base"));
    repository.git({QStringLiteral("switch"), QStringLiteral("--quiet"), QStringLiteral("--create"), QStringLiteral("feature")});
    repository.commit(QStringLiteral("Feature work"));
    repository.git({QStringLiteral("switch"), QStringLiteral("--quiet"), QStringLiteral("main")});
    repository.commit(QStringLiteral("Main work"));
    repository.git({QStringLiteral("merge"), QStringLiteral("--quiet"), QStringLiteral("-m"), QStringLiteral("Merge feature"), QStringLiteral("feature")});
    return repository;
}

TestRepository Fixtures::conflicting()
{
    const QString shared = QStringLiteral("shared.txt");
    TestRepository repository;
    repository.write(shared, "base\n");
    repository.commit(QStringLiteral("Base"));
    repository.git({QStringLiteral("switch"), QStringLiteral("--quiet"), QStringLiteral("--create"), QStringLiteral("topic")});
    repository.write(shared, "topic\n");
    repository.commit(QStringLiteral("Topic work"));
    repository.git({QStringLiteral("switch"), QStringLiteral("--quiet"), QStringLiteral("main")});
    repository.write(shared, "main\n");
    repository.commit(QStringLiteral("Main work"));
    return repository;
}

TestRepository Fixtures::large(int count, bool withFiles)
{
    constexpr int branchCount = 5;
    QByteArray stream;
    int heads[branchCount] = {};
    for (int number = 1; number <= count; ++number) {
        const int branch = number * 7 % branchCount;
        // A topic that was merged starts again from main.
        const int own = heads[branch] ? heads[branch] : heads[0] ? heads[0] : number - 1;
        const int merged = branch == 0 ? number / 5 % (branchCount - 1) + 1 : 0;
        const int other = merged ? std::exchange(heads[merged], 0) : 0;
        const QByteArray subject = "Change " + QByteArray::number(number);
        stream += "commit refs/heads/" + (branch ? "topic" + QByteArray::number(branch) : QByteArray("main")) + "\nmark :" + QByteArray::number(number)
            + "\ncommitter Test User <test@example.com> " + QByteArray::number(1700000000 + number * 60) + " +0000\ndata "
            + QByteArray::number(subject.size()) + '\n' + subject + '\n';
        if (own) {
            stream += "from :" + QByteArray::number(own) + '\n';
        }
        if (other && other != own) {
            stream += "merge :" + QByteArray::number(other) + '\n';
        }
        if (withFiles) {
            const QByteArray content = QByteArray::number(number);
            stream += "M 100644 inline folder" + QByteArray::number(number % 50) + "/file" + QByteArray::number(number % 1000) + ".txt\ndata "
                + QByteArray::number(content.size()) + '\n' + content + '\n';
        }
        stream += '\n';
        heads[branch] = number;
    }

    TestRepository repository;
    repository.write(QStringLiteral(".git/history"), stream);
    repository.git({QStringLiteral("-c"), QStringLiteral("alias.import=!git fast-import --quiet <.git/history"), QStringLiteral("import")});
    return repository;
}

TestRepository Fixtures::detachedHead()
{
    TestRepository repository = linear();
    repository.git({QStringLiteral("switch"), QStringLiteral("--quiet"), QStringLiteral("--detach"), QStringLiteral("HEAD~1")});
    return repository;
}

Fixtures::WithWorktree Fixtures::linkedWorktree()
{
    TestRepository main = linear();
    const QString path = newTemporaryDirectory() + QStringLiteral("/linked");
    main.git({QStringLiteral("worktree"), QStringLiteral("add"), QStringLiteral("--quiet"), QStringLiteral("-b"), QStringLiteral("side"), path});
    TestRepository linked = TestRepository::at(path);
    linked.commit(QStringLiteral("Side work"));
    return {main, linked};
}
