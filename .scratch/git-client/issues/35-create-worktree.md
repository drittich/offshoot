# 35: Create a worktree

Status: ready-for-agent
Blocked by: 33, 34
Spec: ../spec.md (user stories 136)

## What to build

I can check out a branch or commit in a new folder and keep working here undisturbed.

## Acceptance criteria

- [x] The menus of local branches, remote branches and commits, and of the Worktrees section, offer to create a worktree
- [x] A dialog asks for the folder and whether to use the existing branch, a new branch or a detached HEAD; a new branch from a remote one can track it
- [x] A folder outside the current working tree is suggested; a folder that exists and isn't empty, a branch name that isn't valid and a branch that is in use are explained before anything is created
- [x] Creating never changes files, HEAD or uncommitted changes in the open worktree
- [x] I can choose to open the new worktree straight away
- [x] If creating fails, the message shows Git's output, and no new branch is left behind unnoticed
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The entry is also in the Commands menu, for the selected commit, and in the menu of a tag. The heading of the Worktrees section now has a menu, which starts from the open worktree's commit; a worktree's own menu starts from the commit checked out there.
- A branch that is in use can still be picked, and the dialog then says where it is checked out. For such a branch, the dialog starts with a new branch instead.
- The suggested folder is beside the main worktree, such as "project-topic", with a number if that is taken. If the folder chosen with Browse isn't empty, the worktree goes into a new folder inside it.
- A folder inside the open worktree is allowed, because some people keep worktrees in an ignored one. The dialog warns that it is listed as untracked unless it is ignored.
- Opening the new worktree is off by default. Otherwise a message says where it was created.
- If Git fails after creating the branch, the branch is kept and the message says so. If only a hook failed, the message says that the worktree exists; it isn't opened then.
- A branch that is being rebased or bisected in another worktree isn't recognised by the dialog. Git refuses it before creating anything, and its message says where the branch is in use.
