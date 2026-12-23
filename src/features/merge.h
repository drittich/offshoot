#pragma once

#include "windows/mergedialog.h"

class MainWindow;

/// Merges into the current branch, which messages call @p branch, and says what that did.
void merge(MainWindow *window, const MergeSource &source, MergeMode mode, const QString &branch);
