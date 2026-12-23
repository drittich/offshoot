# 04: Ref labels and the left panel

Status: ready-for-agent
Blocked by: 01
Spec: ../spec.md (user stories 21, 22, 45, 46, 47, 48, 49)

## What to build

Branches and tags appear as labels on their commits, and the left panel shows a searchable tree of branches, remotes, tags and stashes that I can use to navigate.

## Acceptance criteria

- [x] Local branches, remote branches and tags have distinct labels, and the current branch is clearly marked
- [x] The tree shows each section with counts and groups slash-separated names into folders
- [x] Searching (F3 in the panel) narrows the tree to matching refs
- [x] Selecting a ref selects its commit in the grid, including when that commit hasn't loaded yet
- [x] Local branches with an upstream show ahead and behind counts; a missing upstream is handled
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Stashes aren't in the grid's history, so selecting one selects the commit it was made on. Ticket 26 adds showing its changes.
- A branch level with its upstream shows no counts; its tooltip names the upstream. A branch whose upstream was deleted shows "(no upstream)".
- `<remote>/HEAD` is left out of the labels and the tree, because it only names the remote's default branch.
- Section counts stay at the full total while searching. Search matches the whole name, including the remote or folder.
- F3 is an action local to the panel until the command registry supports panel shortcuts. Escape leaves the search.
