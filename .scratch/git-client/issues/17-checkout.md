# 17: Check out branches and commits

Status: resolved
Blocked by: 08, 16
Spec: ../spec.md (user stories 50, 82, 83, 84, 85, 86)

## What to build

I can switch to any branch or commit from the grid, left panel or a dialog, and decide what happens to uncommitted work.

## Acceptance criteria

- [x] The commit menu lists each branch at that commit, plus detached checkout with an explanation
- [x] Double-clicking a local branch checks it out; Ctrl+. opens a searchable checkout dialog
- [x] Checking out a remote branch offers a local tracking branch, and handles a local branch of that name already existing
- [x] With uncommitted changes, I can keep, stash or discard them; discarding needs confirmation
- [x] If kept changes would be overwritten, checkout stops with an explanation and nothing is lost
- [x] A branch checked out in another worktree is explained
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Untracked files don't count as uncommitted changes here: they stay in place, and the checkout stops if it would overwrite one. That includes ignored files, which Git by default overwrites silently.
- A stash made by a checkout leaves untracked files out. If the checkout then fails, the changes are put back; if they can't be, the message names the stash.
- Discarding stops if files that the confirmation didn't list have changed since. (Corrected after the final review: it also stops if a listed file has been edited or staged again since.)
- Nothing can be checked out while a merge, rebase, cherry-pick or revert is unfinished. Ticket 19 can offer a way out.
- Leaving a detached HEAD whose commits are on no branch or tag asks first and lists them.
- Creating and checking out a branch (Ctrl+B) offers the same choices, except at the current commit, where no file changes.
- Double-clicking a remote branch opens its dialog too. In the left panel's menu, a tag can be checked out detached.
- An existing local branch is never moved to the remote branch's commit.
