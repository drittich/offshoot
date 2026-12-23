# 09: Compare two commits

Status: ready-for-agent
Blocked by: 06, 08
Spec: ../spec.md (user stories 38, 39, 40, 41, 42, 44)

## What to build

I can compare any two commits, or a commit with my working directory, and always know which side is which.

## Acceptance criteria

- [ ] Ctrl+click on a second commit shows the diff from the first selected (base) to the second (target), whatever their order in the grid
- [ ] The Diff tab names both sides and has a swap action
- [ ] Ctrl+D compares the selected commit with the working directory
- [ ] Ctrl+L marks a base and Ctrl+R compares the selection with it; the marked base is visible in the grid
- [ ] With more than two selected, the Diff tab asks for one or two; Commit shows the most recently selected commit
- [ ] The compare actions appear in the commit context menu with correct availability
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
