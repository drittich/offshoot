#pragma once

#include "repository/diff.h"

#include <QString>

/// Counts files by what happened to them, such as "2 modified, 1 untracked", or says that there are none.
QString changeCounts(const QList<ChangedFile> &files);
