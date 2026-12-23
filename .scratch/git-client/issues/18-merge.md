# 18: Merge and unfinished operations

Status: resolved
Blocked by: 08, 16
Spec: ../spec.md (user stories 91, 95)

## What to build

I can merge a branch or commit into the current branch. If the merge can't complete, a notice stays visible until I continue or abort.

## Acceptance criteria

- [x] Ctrl+M and the commit and branch menus open a merge dialog with fast-forward, no-fast-forward and squash choices
- [x] Success, already up to date and conflict outcomes are each reported clearly
- [x] An unfinished merge shows a prominent notice with Continue and Abort; Continue is disabled while conflicts remain
- [x] The notice also appears for a merge started outside the app or before a restart
- [x] Aborting restores the state before the merge; no terminal editor ever opens
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Ctrl+M suggests the selected commit's branch. On HEAD or a row for uncommitted work it suggests nothing, and the user picks a branch from the list.
- Merging needs a current branch, so it is disabled with a detached HEAD, and while any operation is unfinished.
- The choice in the dialog overrides `merge.ff`, `branch.<name>.mergeOptions` and `merge.autoStash`. The dialog always starts with fast-forward, whatever `merge.ff` says.
- Aborting asks first, because resolved conflicts and anything staged since the merge began are lost. It lists the files that were in conflict. Uncommitted work that the merge doesn't touch survives.
- A squash merge that conflicts can't be continued or aborted, because Git records no merge. The notice says only that files are in conflict, and goes once they are resolved.
- Corrected after the final review: nothing is merged if HEAD isn't where it was when the dialog opened, as for rebase and reset.
- The notice also recognises rebases, cherry-picks, reverts and `git am`, but without buttons until tickets 20 and 21. A bisect isn't recognised.
- The state is read on each refresh, so after resolving conflicts elsewhere the user has to refresh (F5) before Continue is enabled. The notice says so.
