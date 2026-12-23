#pragma once

#include "repository/repository.h"

#include <QString>

/// How to name one side of a conflict, so that nobody has to know what Git means by "ours" and "theirs".
struct ConflictSideText {
    /// Its branch or commit, ready to be part of a sentence: “main”, or 1234567 “Fix the typo”.
    QString name;
    /// What it has to do with the operation, such as "the current branch".
    QString role;
};

struct ConflictSides {
    ConflictSideText ours;
    ConflictSideText theirs;

    const ConflictSideText &side(ConflictSide side) const
    {
        return side == ConflictSide::Ours ? ours : theirs;
    }
};

ConflictSides conflictSides(const Operation &operation, const Head &head);

/// What happened to the file on each side, such as "Changed in “main”, deleted in “topic”".
QString describeConflict(const Conflict &conflict, const ConflictSides &sides);
