# 34: Open another worktree

Status: ready-for-agent
Blocked by: 33
Spec: ../spec.md (user stories 135)

## What to build

I can switch to another worktree without looking for its folder.

## Acceptance criteria

- [x] Double-click, Enter and the context menu open the selected worktree in this window, as opening a repository does
- [x] The message that a branch is in use elsewhere gains an "Open That Worktree" button
- [x] Opening is disabled for the worktree that is already open and for a bare main repository, and explained if the folder is missing
- [x] An unfinished commit message in the worktree I leave is kept
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Enter works only in the panel's rows. In the search field it does nothing.
- A missing folder is explained when the user tries to open the worktree, with the reason if it is locked. The menu entry stays enabled, so that the explanation can be found.
- A "broken" worktree isn't opened: Git would find the repository around its folder, or none.
- The main worktree of a submodule opens in its real folder, which the submodule's configuration names. Choosing a submodule's Git directory with Open Repository now does the same instead of opening it as bare.
- With `--separate-git-dir`, Git doesn't record the main worktree's folder. The message says so and points to Open Repository.
- A path that isn't valid UTF-8 can't be opened, and the message says so.
- In the message about a branch in use, OK stays the default button.
