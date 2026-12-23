#pragma once

class MainWindow;

/// Goes on with the unfinished rebase and says how it ended.
void continueRebase(MainWindow *window);
/// The same, but leaves out the commit it stopped at. Asks first.
void skipRebasedCommit(MainWindow *window);
