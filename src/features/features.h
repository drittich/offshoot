#pragma once

class MainWindow;

/// Adds every feature to a new main window. Each feature registers its own commands and panels.
void addFeatures(MainWindow *window);

// One function per file in this folder.
void addRepositoryCommands(MainWindow *window);
void addLayoutCommands(MainWindow *window);
void addCommitDetails(MainWindow *window);
void addDiff(MainWindow *window);
void addFileTree(MainWindow *window);
void addExternalTools(MainWindow *window);
void addFileHistory(MainWindow *window);
void addRefs(MainWindow *window);
void addOpenWorktree(MainWindow *window);
void addBranchAndTagCommands(MainWindow *window);
void addCreateWorktree(MainWindow *window);
void addCheckout(MainWindow *window);
void addReset(MainWindow *window);
void addGridFilters(MainWindow *window);
void addGridNavigation(MainWindow *window);
void addRemoteCommands(MainWindow *window);
void addPull(MainWindow *window);
void addPush(MainWindow *window);
void addUnfinishedOperation(MainWindow *window);
void addMergeCommands(MainWindow *window);
void addCherryPick(MainWindow *window);
void addRebase(MainWindow *window);
void addWorkingTree(MainWindow *window);
void addCommit(MainWindow *window);
void addCorrections(MainWindow *window);
void addStash(MainWindow *window);
void addWorktreeRemoval(MainWindow *window);
void addSettings(MainWindow *window);
/// The version, and updates from GitHub.
void addHelp(MainWindow *window);
