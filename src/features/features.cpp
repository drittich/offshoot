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
    addGridFilters(window);
    addGridNavigation(window);
    addRemoteCommands(window);
    addWorkingTree(window);
    addCommit(window);
}
