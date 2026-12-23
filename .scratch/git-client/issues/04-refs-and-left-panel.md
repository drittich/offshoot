# 04: Ref labels and the left panel

Status: ready-for-agent
Blocked by: 01
Spec: ../spec.md (user stories 21, 22, 45, 46, 47, 48, 49)

## What to build

Branches and tags appear as labels on their commits, and the left panel shows a searchable tree of branches, remotes, tags and stashes that I can use to navigate.

## Acceptance criteria

- [ ] Local branches, remote branches and tags have distinct labels, and the current branch is clearly marked
- [ ] The tree shows each section with counts and groups slash-separated names into folders
- [ ] Searching (F3 in the panel) narrows the tree to matching refs
- [ ] Selecting a ref selects its commit in the grid, including when that commit hasn't loaded yet
- [ ] Local branches with an upstream show ahead and behind counts; a missing upstream is handled
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
