# 02: Start view and recent repositories

Status: resolved
Blocked by: 01
Spec: ../spec.md (user stories 5, 6, 7, 8)

## What to build

With no repository open I see a start view listing recent repositories. I can switch between them, close the current one, and have the last one reopened at startup.

## Acceptance criteria

- [x] Opened repositories appear most recent first, without duplicates, and persist across restarts
- [x] The last open repository reopens at startup, unless a path was given on the command line or it was closed before exit
- [x] Choosing a repository that no longer exists reports this and offers to remove it from the list
- [x] Ctrl+W closes the repository and returns to the start view
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The offer to remove a missing repository is a button in the message banner, not a dialog. It also appears when the folder exists but is no longer a repository, or when Git would find a different repository around it.
- A last repository that is missing at startup is reported the same way. It stays in the list and is tried again next time unless removed, because it may be on a drive that isn't mounted.
- The start view's list has no size limit.
- Repository > Recent Repositories, added at the user's request, switches directly. It leaves out the open repository, shows at most the 10 most recent others with their paths, and is disabled when there are none.
