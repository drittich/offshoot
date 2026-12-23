# 25: Stage, unstage and discard hunks and lines

Status: resolved
Blocked by: 07, 23
Spec: ../spec.md (user stories 100, 101)

## What to build

In the Commit window I can stage, unstage or discard exactly the hunks or lines I choose.

## Acceptance criteria

- [x] S, U and R act on selected lines; Shift+S, Shift+U and Shift+R act on the hunk
- [x] Files, hunks and lines can be discarded after a confirmation naming what will be lost
- [x] Results are correct for a missing final newline, CRLF line endings, new files and deleted files
- [x] If the file changed since its diff was shown, the action is refused and the diff refreshes
- [x] Line actions are unavailable when the view hides whitespace changes, because the shown diff isn't the real one
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The commands are in the diff's context menu; whole files are discarded with R or the context menu of the unstaged list. Without a selection, the line commands act on the cursor's line. A selected line counts if at least one of its characters is selected, so Shift+Down from the start of a line selects only that line.
- The same commands are in the main window's Diff tab for uncommitted changes, with the same questions. (Added after the final review.) There, one file can be selected at a time.
- R works on unstaged changes only. To discard a staged change, unstage it first.
- A right click in any diff now moves the cursor to the clicked line, unless it is in the selection, so that the menu acts on that line.
- If a line without a final newline gets another line after it, it gains a newline in the file's style.
- Changes of name or mode aren't lines: they stay as they are, and are staged or unstaged with the whole file.
- Not available for conflicts, symbolic links, submodules, binary files, and files that were renamed on disk after `git add --intent-to-add`.
- Without context lines, Git sometimes matches repeated lines differently. The action is then refused, with the advice to show more context.
- Whole files are refused if they changed on disk since the lists were read. Discarding never deletes a file or folder that is in the way of one to be restored, unless that was selected too.
- With `core.autocrlf`, discarding a line can change line endings in the rest of the file on disk, as with any checkout by Git. The contents that Git sees stay the same.
