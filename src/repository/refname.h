#pragma once

#include "repository/ref.h"

/**
 * Explains why a new branch or tag can't have this name, or returns an empty string if it can.
 *
 * @p kind is LocalBranch or Tag, and @p existing the refs it must not clash with. When renaming, leave
 * out the ref being renamed.
 */
QString refNameProblem(Ref::Kind kind, const QString &name, const QList<Ref> &existing);
