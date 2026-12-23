# 33: List worktrees in the left panel

Status: ready-for-agent
Blocked by: 04, 16, 17
Spec: ../spec.md (user stories 133, 134)

## What to build

I can see all worktrees of the repository, and what each one has checked out.

## Acceptance criteria

- [ ] The left panel has a Worktrees section with each worktree's folder name and its branch, or the short commit id if its HEAD is detached; the full path is in the tooltip
- [ ] The worktree that is open is marked, and the main one can be told apart from the linked ones
- [ ] A locked worktree is marked, with the reason if there is one; one whose folder is missing is marked too
- [ ] A repository without linked worktrees doesn't get a cluttered panel
- [ ] The section follows the panel's search and refreshes with the rest, including worktrees added or removed on the command line
- [ ] Selecting a worktree selects the commit it has checked out in the grid
- [ ] Bare repositories and paths with unusual characters are listed correctly
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
