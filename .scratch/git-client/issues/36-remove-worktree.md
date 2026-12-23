# 36: Remove worktrees and clean up

Status: ready-for-agent
Blocked by: 33
Spec: ../spec.md (user stories 137, 138)

## What to build

I can remove a worktree I'm done with, and clean up those whose folders are gone, without losing work by accident.

## Acceptance criteria

- [ ] Removing always asks first, naming the folder and branch, and says that the branch and its commits stay
- [ ] If the worktree has uncommitted or untracked files, the confirmation lists them and says they will be lost; only then is Git told to force it
- [ ] If the worktree changed after the confirmation was shown, nothing is removed
- [ ] If HEAD is detached there at a commit that no branch or tag contains, the confirmation says so
- [ ] Removing is disabled for the main worktree and the one that is open; a locked one is explained with its reason and never forced
- [ ] Clean up lists the entries whose folders are missing and removes only those after a confirmation; locked entries stay
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
