# 26: Stash changes

Status: ready-for-agent
Blocked by: 08, 16
Spec: ../spec.md (user stories 111, 112, 113)

## What to build

I can set work aside, look at what a stash holds, and restore or drop it.

## Acceptance criteria

- [ ] Ctrl+Alt+Up stashes with an optional message and optional untracked files; Ctrl+Alt+Down pops the latest stash
- [ ] Selecting a stash in the left panel shows its changes, including any untracked files
- [ ] A chosen stash can be applied, popped or dropped; dropping needs confirmation
- [ ] A pop that conflicts keeps the stash and says so; its conflicts are visible in the working directory
- [ ] Acting on a stash after the list changed outside the app never affects a different stash
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
