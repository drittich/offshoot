#include "features/features.h"

void addFeatures(MainWindow *window)
{
    addRepositoryCommands(window);
    addRefs(window);
    addGridFilters(window);
}
