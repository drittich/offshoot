#pragma once

#include "repository/repository.h"

// What the changes that involve a stash share. The UI uses Repository instead.

/// Prints the commit of the latest stash, or nothing if there is none.
inline const GitArguments latestStashArguments{"rev-parse", "--verify", "--quiet", "refs/stash"};

/// Stashes the uncommitted changes. Calls back with the commit of the new stash, or empty if there was nothing to stash.
/// Never call it while a merge or something similar is unfinished, because Git would forget about that.
void pushStash(const GitRunner &git, const QString &message, bool includeUntracked, Repository::Callback<QByteArray> done);
