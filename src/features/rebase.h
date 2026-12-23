#pragma once

#include "repository/repository.h"

class MainWindow;

/// Rebases the current branch, as it is in @p head, onto a commit that was just fetched. Shows the preview first only if the user
/// should know something: uncommitted changes, merges that aren't kept, or a remote branch that was rewritten.
void rebaseOntoFetched(MainWindow *window, const Head &head, const FetchedBranch &fetched, const QString &name);

/// Goes on with the unfinished rebase and says how it ended.
void continueRebase(MainWindow *window);
/// The same, but leaves out the commit it stopped at. Asks first.
void skipRebasedCommit(MainWindow *window);
