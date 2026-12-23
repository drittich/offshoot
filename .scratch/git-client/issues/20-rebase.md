# 20: Rebase the current branch

Status: ready-for-agent
Blocked by: 19
Spec: ../spec.md (user stories 92, 95, 97)

## What to build

I can rebase the current branch onto a selected commit and work through any conflicts.

## Acceptance criteria

- [ ] Ctrl+Shift+E and the commit menu start a rebase after showing what will be moved and where
- [ ] The unfinished-operation notice shows progress and offers Continue, Skip and Abort
- [ ] Conflict sides are labelled correctly even though rebase reverses ours and theirs
- [ ] Uncommitted changes that prevent a rebase are explained; nothing is stashed automatically
- [ ] A rebase started on the command line is recognised, and aborting restores the original branch
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
