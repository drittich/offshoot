# 02: Start view and recent repositories

Status: ready-for-agent
Blocked by: 01
Spec: ../spec.md (user stories 5, 6, 7, 8)

## What to build

With no repository open I see a start view listing recent repositories. I can switch between them, close the current one, and have the last one reopened at startup.

## Acceptance criteria

- [ ] Opened repositories appear most recent first, without duplicates, and persist across restarts
- [ ] The last open repository reopens at startup, unless a path was given on the command line or it was closed before exit
- [ ] Choosing a repository that no longer exists reports this and offers to remove it from the list
- [ ] Ctrl+W closes the repository and returns to the start view
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
