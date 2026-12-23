# 34: Open another worktree

Status: ready-for-agent
Blocked by: 33
Spec: ../spec.md (user stories 135)

## What to build

I can switch to another worktree without looking for its folder.

## Acceptance criteria

- [ ] Double-click, Enter and the context menu open the selected worktree in this window, as opening a repository does
- [ ] The message that a branch is in use elsewhere gains an "Open That Worktree" button
- [ ] Opening is disabled for the worktree that is already open and for a bare main repository, and explained if the folder is missing
- [ ] An unfinished commit message in the worktree I leave is kept
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
