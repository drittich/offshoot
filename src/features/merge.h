#pragma once

#include "repository/repository.h"
#include "windows/mergedialog.h"

class MainWindow;

/// Merges into the current branch, if HEAD is still as in @p head, and says what that did.
void merge(MainWindow *window, const MergeSource &source, MergeMode mode, const Head &head);
