# 09: Compare two commits

Status: ready-for-agent
Blocked by: 06, 08
Spec: ../spec.md (user stories 38, 39, 40, 41, 42, 44)

## What to build

I can compare any two commits, or a commit with my working directory, and always know which side is which.

## Acceptance criteria

- [x] Ctrl+click on a second commit shows the diff from the first selected (base) to the second (target), whatever their order in the grid
- [x] The Diff tab names both sides and has a swap action
- [x] Ctrl+D compares the selected commit with the working directory
- [x] Ctrl+L marks a base and Ctrl+R compares the selection with it; the marked base is visible in the grid
- [x] With more than two selected, the Diff tab asks for one or two; Commit shows the most recently selected commit
- [x] The compare actions appear in the commit context menu with correct availability
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The Diff tab has a bar with "Base (A)", "Target (B)", Swap and Stop Comparing. Stop returns to the selected commit's own changes; it was added because a comparison made with a key would otherwise end only when another row is selected.
- Ctrl+D and Ctrl+R bring the Diff tab to the front but leave the focus in the grid, and leave the selection alone.
- Ctrl+L on the marked base removes the mark. The mark survives refreshes and filters that hide the commit, and ends when another repository opens.
- With several commits selected, Ctrl+D, Ctrl+L and Ctrl+R act on the latest one, or the one that was right-clicked.
- The rows for uncommitted work can also be compared, by Ctrl+click or with Ctrl+R, but can't be marked as the base.
- Comparing with the working directory lists untracked files too. A file that the commit has, but that is now untracked, is listed both as deleted and as untracked.
- Swapping keeps the word "untracked" for such files, and shows their lines as removed.
