#include "views/conflictsides.h"

#include "repository/commit.h"

#include <KLocalizedString>

namespace
{
/// The names go on buttons.
QString shortened(const QString &text)
{
    constexpr int maximumCharacters = 40;
    return text.size() > maximumCharacters ? text.first(maximumCharacters) + QStringLiteral("…") : text;
}

QString quoted(const QString &name)
{
    return i18nc("name of a branch or tag", "“%1”", shortened(name));
}

QString commitText(const Operation &operation)
{
    return i18nc("short commit hash, subject", "%1 “%2”", operation.shortCommit, shortened(operation.subject));
}

ConflictSideText currentSide(const Operation &operation, const Head &head)
{
    if (operation.kind == Operation::Kind::Rebase && !operation.onto.isEmpty()) {
        const QString name = operation.ontoName.isEmpty() ? shortCommitId(operation.onto) : quoted(operation.ontoName);
        return {.name = name,
                .role = operation.rebasedBranch.isEmpty()
                    ? i18n("what you are rebasing onto, with your commits that are already rebased")
                    : i18n("what you are rebasing %1 onto, with your commits that are already rebased", quoted(operation.rebasedBranch))};
    }
    if (head.isDetached()) {
        return {.name = head.shortCommit, .role = i18n("the commit that is checked out")};
    }
    return {.name = quoted(head.branch), .role = i18n("the current branch")};
}

ConflictSideText appliedSide(const Operation &operation)
{
    if (!operation.stash.isEmpty()) {
        return {.name = i18nc("message of a stash", "stash “%1”", shortened(operation.stash)), .role = i18n("the stashed changes")};
    }
    const QString unknown = i18n("the other version");
    if (operation.commit.isEmpty()) {
        return operation.kind == Operation::Kind::ApplyPatches ? ConflictSideText{.name = i18n("the patch"), .role = i18n("the changes being applied")}
                                                               : ConflictSideText{.name = unknown, .role = i18n("the changes being applied")};
    }
    switch (operation.kind) {
    case Operation::Kind::Merge:
    case Operation::Kind::Conflicts:
        return {.name = operation.commitName.isEmpty() ? commitText(operation) : quoted(operation.commitName), .role = i18n("what is being merged")};
    case Operation::Kind::Rebase:
        return {.name = commitText(operation),
                .role = operation.rebasedBranch.isEmpty() ? i18n("your commit that is being rebased")
                                                          : i18n("your commit from %1 that is being rebased", quoted(operation.rebasedBranch))};
    case Operation::Kind::CherryPick:
        return {.name = commitText(operation), .role = i18n("the commit being cherry-picked")};
    case Operation::Kind::Revert:
        return {.name = i18nc("the state before a commit", "before %1", commitText(operation)), .role = i18n("the state without the commit being reverted")};
    case Operation::Kind::None:
    case Operation::Kind::ApplyPatches:
        break;
    }
    return {.name = unknown, .role = i18n("the changes being applied")};
}

QString describeVersions(const Conflict &conflict, const ConflictSides &sides)
{
    const QString ours = sides.ours.name;
    const QString theirs = sides.theirs.name;
    if (conflict.ours.exists() && conflict.theirs.exists()) {
        return conflict.base.exists() ? i18n("Changed on both sides") : i18n("Added on both sides");
    }
    if (!conflict.ours.exists() && !conflict.theirs.exists()) {
        return i18n("Deleted or renamed on both sides");
    }
    const QString having = conflict.ours.exists() ? ours : theirs;
    const QString lacking = conflict.ours.exists() ? theirs : ours;
    return conflict.base.exists() ? i18n("Changed in %1, deleted in %2", having, lacking) : i18n("Added or renamed only in %1", having);
}
}

ConflictSides conflictSides(const Operation &operation, const Head &head)
{
    return {.ours = currentSide(operation, head), .theirs = appliedSide(operation)};
}

QString describeConflict(const Conflict &conflict, const ConflictSides &sides)
{
    const QString text = describeVersions(conflict, sides);
    return conflict.isSubmodule() ? i18nc("what happened to a submodule", "%1 (submodule)", text) : text;
}
