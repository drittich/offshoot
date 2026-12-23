# 22: Reset the current branch

Status: resolved
Blocked by: 08, 16
Spec: ../spec.md (user stories 94)

## What to build

I can move the current branch to a selected commit, understanding what each reset mode will do.

## Acceptance criteria

- [x] The commit menu opens a dialog that explains soft, mixed and hard modes
- [x] The dialog states which commits leave the branch and, for hard mode, which uncommitted changes will be lost
- [x] Hard reset needs a further confirmation that defaults to Cancel; cancelling changes nothing
- [x] With a detached HEAD the wording makes clear that no branch is being moved
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Mixed is the default, as in Git. The dialog lists every commit that leaves and marks those on no other branch or tag. The confirmation states both counts. (Corrected after the final review: it lists every commit and file in full, as all confirmations now do. They used to name only the first ten items and shorten long names.)
- Git's hard reset also replaces untracked and ignored files where the commit has a file of its own. These are listed as lost too.
- A hard reset leaves the contents of submodules alone, even with `submodule.recurse` set, so changes inside them aren't listed.
- Nothing is reset if HEAD has moved since the dialog opened, or if a hard reset would lose a file that wasn't listed. (Corrected after the final review: nor if a listed file has been edited or staged again since.)
- Like checkout, a reset is refused while a merge, rebase, cherry-pick or revert is unfinished.
- Resetting to the current commit is allowed, to unstage or discard changes. The command is disabled in a bare repository and on a branch without commits.
