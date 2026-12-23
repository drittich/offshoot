#pragma once

#include "harness/testrepository.h"

/// Ready-made repositories. Add one here when more than one test file needs it.
namespace Fixtures
{
/// No commits yet, on branch main.
TestRepository empty();

/// Commits "Commit 1" to "Commit <count>" on main.
TestRepository linear(int count = 3);

/// "Base" on main, then "Feature work" on branch feature and "Main work" on main, merged by "Merge feature".
TestRepository merged();

/// "Base" on main, then "Topic work" on branch topic and "Main work" on main, which both changed shared.txt.
/// Each also adds a file named after its subject.
TestRepository conflicting();

/// @p count generated commits, "Change 1" being the root: main keeps merging four short-lived topics.
/// With files, commit N changes "folder<N % 50>/file<N % 1000>.txt".
TestRepository large(int count, bool withFiles = false);

/// linear() with HEAD detached at "Commit 2". Main still points at "Commit 3".
TestRepository detachedHead();

/// linear() with a second working tree on the new branch side, whose own commit is "Side work".
struct WithWorktree {
    TestRepository main;
    TestRepository linked;
};
WithWorktree linkedWorktree();
}
