#include "features/features.h"

void addFeatures(MainWindow *window)
{
    addRepositoryCommands(window);
    addLayoutCommands(window);
    addCommitDetails(window);
    addDiff(window);
    addFileTree(window);
    addRefs(window);
    addBranchAndTagCommands(window);
    addGridFilters(window);
    addRemoteCommands(window);
    addWorkingTree(window);
}
