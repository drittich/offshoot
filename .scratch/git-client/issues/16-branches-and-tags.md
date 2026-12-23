# 16: Create, rename and delete branches and tags

Status: ready-for-agent
Blocked by: 04, 05
Spec: ../spec.md (user stories 16, 51, 87, 88, 89, 90, 128, 129, 130)

## What to build

I can manage branches and tags from the grid and left panel. This is the first ticket that changes a repository, so it also establishes how every action is run, confirmed, reported and refreshed.

## Acceptance criteria

- [ ] Ctrl+B creates a branch at the selected commit, optionally checking it out; F2 renames and Delete deletes a branch
- [ ] Ctrl+T creates a lightweight or annotated tag; tags can be deleted
- [ ] Invalid or existing names are explained before the command runs
- [ ] Deleting an unmerged branch needs a confirmation that states what will be lost; the current branch can't be deleted
- [ ] The commit menu and each kind of ref in the left panel offer only the actions that apply; the rest are disabled
- [ ] Only one state-changing command runs at a time per repository, and the view refreshes afterwards, whether it succeeded or failed
- [ ] A failure shows the Git command and its full output; an existing lock file is reported, never deleted
- [ ] Destructive confirmations default to Cancel, and cancelling leaves the repository unchanged
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
