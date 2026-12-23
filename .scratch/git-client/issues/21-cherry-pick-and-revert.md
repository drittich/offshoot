# 21: Cherry-pick and revert

Status: ready-for-agent
Blocked by: 19
Spec: ../spec.md (user stories 93, 95)

## What to build

I can apply or undo a single commit on the current branch from the commit menu.

## Acceptance criteria

- [ ] Both actions are in the commit menu and are disabled for artificial rows
- [ ] A merge commit requires choosing the mainline parent, with parents described by subject
- [ ] Conflicts use the same notice and resolution flow, with Continue, Skip and Abort
- [ ] A result with no changes is explained and doesn't leave me stuck
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
