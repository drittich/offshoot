#include "harness/fixtures.h"

#include "harness/environment.h"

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
