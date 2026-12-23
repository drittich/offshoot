# 33: List worktrees in the left panel

Status: ready-for-agent
Blocked by: 04, 16, 17
Spec: ../spec.md (user stories 133, 134)

## What to build

I can see all worktrees of the repository, and what each one has checked out.

## Acceptance criteria

- [x] The left panel has a Worktrees section with each worktree's folder name and its branch, or the short commit id if its HEAD is detached; the full path is in the tooltip
- [x] The worktree that is open is marked, and the main one can be told apart from the linked ones
- [x] A locked worktree is marked, with the reason if there is one; one whose folder is missing is marked too
- [x] A repository without linked worktrees doesn't get a cluttered panel
- [x] The section follows the panel's search and refreshes with the rest, including worktrees added or removed on the command line
- [x] Selecting a worktree selects the commit it has checked out in the grid
- [x] Bare repositories and paths with unusual characters are listed correctly
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The section comes last in the panel and appears only if there are linked worktrees. It starts open.
- The open worktree is bold with a checkmark, like the current branch. The main one says "(main worktree)". The lock reason is in the tooltip.
- A worktree whose folder exists but has lost its connection to the repository is marked "broken" instead of "folder missing".
- The grid now also shows what other worktrees have checked out, because a detached HEAD there can have commits that no branch or tag leads to. As with refs, a filter can still hide them, and the grid then says so.
- The search matches the folder's name and the branch or commit, not the full path.
- If the open repository is a linked worktree of a submodule, or of a repository made with `--separate-git-dir`, Git gives the Git directory as the main worktree's path, and so does the panel. If the main one is open, its real folder is shown.
