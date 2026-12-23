# 17: Check out branches and commits

Status: ready-for-agent
Blocked by: 08, 16
Spec: ../spec.md (user stories 50, 82, 83, 84, 85, 86)

## What to build

I can switch to any branch or commit from the grid, left panel or a dialog, and decide what happens to uncommitted work.

## Acceptance criteria

- [ ] The commit menu lists each branch at that commit, plus detached checkout with an explanation
- [ ] Double-clicking a local branch checks it out; Ctrl+. opens a searchable checkout dialog
- [ ] Checking out a remote branch offers a local tracking branch, and handles a local branch of that name already existing
- [ ] With uncommitted changes, I can keep, stash or discard them; discarding needs confirmation
- [ ] If kept changes would be overwritten, checkout stops with an explanation and nothing is lost
- [ ] A branch checked out in another worktree is explained
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
