#include "features/features.h"

void addFeatures(MainWindow *window)
{
    addRepositoryCommands(window);
    addLayoutCommands(window);
    addCommitDetails(window);
    addRefs(window);
    addBranchAndTagCommands(window);
    addGridFilters(window);
}
