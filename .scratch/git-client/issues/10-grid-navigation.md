# 10: Navigate the revision grid

Status: ready-for-agent
Blocked by: 05
Spec: ../spec.md (user stories 17, 24, 25, 28, 29, 30, 31, 32)

## What to build

I can move around history from the keyboard, jump straight to a commit, and keep my place when the view refreshes.

## Acceptance criteria

- [ ] Ctrl+P and Ctrl+N go to parent and child; Ctrl+Left and Ctrl+Right go to first and last parent
- [ ] Alt+Left and Alt+Right move through previously selected commits
- [ ] Ctrl+Shift+G goes to a SHA or ref name and explains when there is no match; Ctrl+Shift+C selects the checked-out commit
- [ ] Typing in the grid quick-searches subjects and authors, with Alt+Down and Alt+Up for next and previous matches
- [ ] Commits by the selected commit's author are highlighted
- [ ] Dates can be switched between relative and absolute, and the choice persists
- [ ] Refreshing keeps selection and scroll position when the commit still exists, and falls back sensibly when it doesn't
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
