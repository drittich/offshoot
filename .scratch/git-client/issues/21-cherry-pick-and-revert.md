# 21: Cherry-pick and revert

Status: resolved
Blocked by: 19
Spec: ../spec.md (user stories 93, 95)

## What to build

I can apply or undo a single commit on the current branch from the commit menu.

## Acceptance criteria

- [x] Both actions are in the commit menu and are disabled for artificial rows
- [x] A merge commit requires choosing the mainline parent, with parents described by subject
- [x] Conflicts use the same notice and resolution flow, with Continue, Skip and Abort
- [x] A result with no changes is explained and doesn't leave me stuck
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Both actions start at once, without a dialog, and a message says what happened. For a merge commit, a dialog lists the parents by number, short id and subject. None is preselected.
- Cherry-pick is also disabled for the current commit, whose changes are always there already. Both are disabled while another operation is unfinished.
- Corrected after the final review: nothing is changed if HEAD isn't where the window showed it.
- If the result has no changes, the commit is left out and the user is told, both at the start and after resolving conflicts. Nothing is left unfinished.
- If a revert can't be committed, for example because signing fails, it is undone completely, because Git wouldn't offer Skip or Abort. A cherry-pick stays unfinished and can be continued.
- Skip and Abort ask first, and do nothing if the operation has changed meanwhile. A series started on the command line is supported too. Aborting it removes the commits it created, which the confirmation says.
