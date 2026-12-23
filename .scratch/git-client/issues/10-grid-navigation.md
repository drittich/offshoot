# 10: Navigate the revision grid

Status: ready-for-agent
Blocked by: 05
Spec: ../spec.md (user stories 17, 24, 25, 28, 29, 30, 31, 32)

## What to build

I can move around history from the keyboard, jump straight to a commit, and keep my place when the view refreshes.

## Acceptance criteria

- [x] Ctrl+P and Ctrl+N go to parent and child; Ctrl+Left and Ctrl+Right go to first and last parent
- [x] Alt+Left and Alt+Right move through previously selected commits
- [x] Ctrl+Shift+G goes to a SHA or ref name and explains when there is no match; Ctrl+Shift+C selects the checked-out commit
- [x] Typing in the grid quick-searches subjects and authors, with Alt+Down and Alt+Up for next and previous matches
- [x] Commits by the selected commit's author are highlighted
- [x] Dates can be switched between relative and absolute, and the choice persists
- [x] Refreshing keeps selection and scroll position when the commit still exists, and falls back sensibly when it doesn't
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Parent, child, first and last parent, and the match keys work while the focus is in the grid. Back, Forward, Go to Commit and Go to Current Commit work in the whole window, so Alt+Left also returns from a link in the Commit tab.
- Go to Child picks the child closest above. The parent of Working directory is Commit index, and that one's parent is HEAD; Go to Child leads the other way when HEAD has no child of its own.
- Back and Forward include Working directory and Commit index, and pass over commits that no longer exist.
- Go to Commit takes anything Git can resolve to one commit, such as `HEAD~3`. A remote branch needs its remote's name. A commit that no branch or tag leads to gets a message, because the grid can't show it.
- A quick search looks for the text anywhere in the subject or author, ignoring case, and goes round at the end. After two seconds without typing the search box disappears, and the next letter starts a new search. Alt+Down and Alt+Up keep using the last one. Escape and Backspace work while the box is visible.
- Authors are compared by name, because the history doesn't hold email addresses. Their rows have a tint and a bold name.
- Dates are relative at first, as in the reference images. The full date is in the tooltip. View > Show Relative Dates changes it.
- On a refresh the old rows stay until the new ones reach the selected rows and those in view, so nothing jumps. At the top, the grid stays at the top, so new commits are visible. If the top row in view is gone, the next one that still exists keeps its place. If all selected commits are gone, HEAD is selected.
