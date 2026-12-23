#include "features/features.h"

void addFeatures(MainWindow *window)
{
    addRepositoryCommands(window);
    addLayoutCommands(window);
    addCommitDetails(window);
    addDiff(window);
    addFileTree(window);
    addExternalTools(window);
    addFileHistory(window);
    addRefs(window);
    addOpenWorktree(window);
    addBranchAndTagCommands(window);
    addCreateWorktree(window);
    addCheckout(window);
    addReset(window);
    addGridFilters(window);
    addGridNavigation(window);
    addMergeCommands(window);
    addCherryPick(window);
    addRebase(window);
    addUnfinishedOperation(window);
    addRemoteCommands(window);
    addPull(window);
    addPush(window);
    addWorkingTree(window);
    addCommit(window);
    addCorrections(window);
    addStash(window);
    addWorktreeRemoval(window);
    addSettings(window);
    addHelp(window);
}
