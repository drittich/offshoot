# 36: Remove worktrees and clean up

Status: ready-for-agent
Blocked by: 33
Spec: ../spec.md (user stories 137, 138)

## What to build

I can remove a worktree I'm done with, and clean up those whose folders are gone, without losing work by accident.

## Acceptance criteria

- [x] Removing always asks first, naming the folder and branch, and says that the branch and its commits stay
- [x] If the worktree has uncommitted or untracked files, the confirmation lists them and says they will be lost; only then is Git told to force it
- [x] If the worktree changed after the confirmation was shown, nothing is removed
- [x] If HEAD is detached there at a commit that no branch or tag contains, the confirmation says so
- [x] Removing is disabled for the main worktree and the one that is open; a locked one is explained with its reason and never forced
- [x] Clean up lists the entries whose folders are missing and removes only those after a confirmation; locked entries stay
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The confirmation also lists ignored files, submodules and other repositories in the folder, and files that Git was told not to check for changes. It mentions an unfinished merge, rebase or similar. Git deletes some of these without having to be forced.
- "Changed" covers every file and folder in the worktree, including ignored ones, and also its branch, commit, lock and unfinished operation. A build that is still writing there therefore stops the removal.
- Everything is checked again just before Git is started. A change in the instant between that check and Git's own deletion can't be noticed when Git is forced.
- Git also insists on being forced if the worktree has submodules, even without changes. The app does so after the same confirmation.
- A worktree that has another one inside its folder can't be removed, because Git would delete the inner one's files as well.
- Removing one whose folder is missing asks as clean up does, for that one only. Broken worktrees, whose folders still exist, are explained but neither removed nor cleaned up.
- Clean up never deletes a folder, even if it comes back while Git is starting. It is in the Commands menu too. If one entry fails, those before it are already gone.
- Commits that only a missing worktree with a detached HEAD has are listed in the clean-up confirmation too.
- Both commands have no shortcut. Delete in the left panel does nothing on a worktree.
