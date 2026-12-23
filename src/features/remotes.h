#pragma once

#include "repository/remote.h"

#include <functional>

class MainWindow;

/// Reads the remotes, which may have changed since the last refresh, for a command that needs them.
void withRemotes(MainWindow *window, const std::function<void(const Remotes &)> &then);

/// Fetches while a dialog shows the progress.
void fetch(MainWindow *window, const FetchOptions &options);
