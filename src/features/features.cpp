#include "features/features.h"

void addFeatures(MainWindow *window)
{
    addRepositoryCommands(window);
    addLayoutCommands(window);
    addCommitDetails(window);
    addDiff(window);
    addRefs(window);
    addBranchAndTagCommands(window);
    addCheckout(window);
    addGridFilters(window);
    addRemoteCommands(window);
    addWorkingTree(window);
    addCommit(window);
}
