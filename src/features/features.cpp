#include "features/features.h"

void addFeatures(MainWindow *window)
{
    addRepositoryCommands(window);
    addLayoutCommands(window);
    addCommitDetails(window);
    addDiff(window);
    addRefs(window);
    addBranchAndTagCommands(window);
    addGridFilters(window);
    addMergeCommands(window);
    addUnfinishedOperation(window);
    addWorkingTree(window);
}
