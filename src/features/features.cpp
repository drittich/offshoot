#include "features/features.h"

void addFeatures(MainWindow *window)
{
    addRepositoryCommands(window);
    addLayoutCommands(window);
    addCommitDetails(window);
    addDiff(window);
    addFileTree(window);
    addFileHistory(window);
    addRefs(window);
    addBranchAndTagCommands(window);
    addCheckout(window);
    addReset(window);
    addGridFilters(window);
    addGridNavigation(window);
    addMergeCommands(window);
    addCherryPick(window);
    addUnfinishedOperation(window);
    addRemoteCommands(window);
    addWorkingTree(window);
    addCommit(window);
    addCorrections(window);
    addStash(window);
}
