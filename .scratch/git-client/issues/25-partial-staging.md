# 25: Stage, unstage and discard hunks and lines

Status: ready-for-agent
Blocked by: 07, 23
Spec: ../spec.md (user stories 100, 101)

## What to build

In the Commit window I can stage, unstage or discard exactly the hunks or lines I choose.

## Acceptance criteria

- [ ] S, U and R act on selected lines; Shift+S, Shift+U and Shift+R act on the hunk
- [ ] Files, hunks and lines can be discarded after a confirmation naming what will be lost
- [ ] Results are correct for a missing final newline, CRLF line endings, new files and deleted files
- [ ] If the file changed since its diff was shown, the action is refused and the diff refreshes
- [ ] Line actions are unavailable when the view hides whitespace changes, because the shown diff isn't the real one
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
