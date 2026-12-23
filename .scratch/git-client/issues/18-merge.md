# 18: Merge and unfinished operations

Status: ready-for-agent
Blocked by: 08, 16
Spec: ../spec.md (user stories 91, 95)

## What to build

I can merge a branch or commit into the current branch. If the merge can't complete, a notice stays visible until I continue or abort.

## Acceptance criteria

- [ ] Ctrl+M and the commit and branch menus open a merge dialog with fast-forward, no-fast-forward and squash choices
- [ ] Success, already up to date and conflict outcomes are each reported clearly
- [ ] An unfinished merge shows a prominent notice with Continue and Abort; Continue is disabled while conflicts remain
- [ ] The notice also appears for a merge started outside the app or before a restart
- [ ] Aborting restores the state before the merge; no terminal editor ever opens
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
