# 35: Create a worktree

Status: ready-for-agent
Blocked by: 33, 34
Spec: ../spec.md (user stories 136)

## What to build

I can check out a branch or commit in a new folder and keep working here undisturbed.

## Acceptance criteria

- [ ] The menus of local branches, remote branches and commits, and of the Worktrees section, offer to create a worktree
- [ ] A dialog asks for the folder and whether to use the existing branch, a new branch or a detached HEAD; a new branch from a remote one can track it
- [ ] A folder outside the current working tree is suggested; a folder that exists and isn't empty, a branch name that isn't valid and a branch that is in use are explained before anything is created
- [ ] Creating never changes files, HEAD or uncommitted changes in the open worktree
- [ ] I can choose to open the new worktree straight away
- [ ] If creating fails, the message shows Git's output, and no new branch is left behind unnoticed
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
