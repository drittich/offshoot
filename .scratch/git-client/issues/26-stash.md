# 26: Stash changes

Status: ready-for-agent
Blocked by: 08, 16
Spec: ../spec.md (user stories 111, 112, 113)

## What to build

I can set work aside, look at what a stash holds, and restore or drop it.

## Acceptance criteria

- [x] Ctrl+Alt+Up stashes with an optional message and optional untracked files; Ctrl+Alt+Down pops the latest stash
- [x] Selecting a stash in the left panel shows its changes, including any untracked files
- [x] A chosen stash can be applied, popped or dropped; dropping needs confirmation
- [x] A pop that conflicts keeps the stash and says so; its conflicts are visible in the working directory
- [x] Acting on a stash after the list changed outside the app never affects a different stash
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Choosing a stash selects the commit it was made on, as before, and brings the Diff tab to the front with the stash's changes. Untracked files are a group of their own. Selecting or clicking anything else returns to that commit's changes. The Commit tab keeps showing the commit it was made on.
- Ctrl+Alt+Down pops the latest stash that the app shows. If a newer one was made elsewhere since, nothing is popped and the list is refreshed. The commands in the left panel's menu always act on the chosen stash, whatever its number is by now, or say that it no longer exists.
- Git can only drop a stash by number. If another program changes the list in the instant between finding the number and dropping, the app notices from Git's answer, puts the wrongly dropped stash back on top of the list and says so.
- What was staged is restored as staged, unless something else is staged now or it no longer fits. Then everything comes back unstaged, except new files.
- Nothing is restored if an untracked file from the stash already exists, or while there are unresolved conflicts.
- Like a checkout, stashing refuses while a merge, rebase, cherry-pick or revert is unfinished, because it would cancel a merge.
- A conflict is reported in the failure dialog, with the files. They are then listed under Working directory, and ticket 18's notice stays until they are resolved. There is nothing to continue or abort.
- Choosing a stash ends a comparison made with a command, and comparing ends showing the stash.
- Delete in the left panel doesn't drop a stash; the menu entry does.
