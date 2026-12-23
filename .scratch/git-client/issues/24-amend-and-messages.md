# 24: Amend, message history and fixup commits

Status: ready-for-agent
Blocked by: 23
Spec: ../spec.md (user stories 103, 104, 106, 110)

## What to build

I can correct my last commit, reuse messages without retyping, and prepare fixup or squash commits.

## Acceptance criteria

- [x] Amend pre-fills the last message and can change the message, the contents or both
- [x] Amending a commit already on its remote gives a warning first
- [x] An unfinished message is kept per repository when the window closes, and cleared after a successful commit
- [x] Recent messages can be chosen from a list
- [x] Ctrl+X and Ctrl+Shift+X in the grid create fixup and squash commits for the selected commit from the staged changes, and explain when nothing is staged
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The app keeps unfinished messages in its own configuration, by working tree, and writes them within a second of typing. They survive a crash, and a commit that fails after its repository was closed.
- An ordinary commit, amending a certain commit, and a merge or squash message each have an unfinished message of their own. Switching Amend on and off therefore loses nothing. If the window has to change the message by itself, for example because a merge began, it says so.
- The window always opens with Amend off, so that nobody amends by accident. An unfinished amended message comes back when Amend is switched on.
- Recent Messages lists other unfinished messages, then the messages of the last 30 commits on the current branch without merges. Undo brings back the text that a chosen message replaced.
- Git's prepared message for a merge, squash, cherry-pick or revert is filled in, without the list of conflicted files.
- "On its remote" means that a remote branch here contains the commit, as of the last fetch or push.
- Amending is disabled while any operation is unfinished, including a rebase that stopped to let the user edit a commit. Ticket 20 may want to allow that.
- Ctrl+X and Ctrl+Shift+X create the commit at once, without asking for a message. They refuse a commit that isn't part of the current branch.
