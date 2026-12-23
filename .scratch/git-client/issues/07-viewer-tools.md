# 07: Diff viewer reading tools

Status: ready-for-agent
Blocked by: 06
Spec: ../spec.md (user stories 59, 60, 61, 62, 63, 64, 66)

## What to build

The text and diff viewer helps me read and move around: word-level highlights, syntax colouring, search, change navigation and context control.

## Acceptance criteria

- [x] Changed words are highlighted within lines (Ctrl+D toggles); syntax highlighting can be toggled with X
- [x] Alt+Down and Alt+Up move between changes
- [x] Ctrl++ and Ctrl+- change context lines, Ctrl+E shows the entire file, and Ctrl+Shift+W ignores whitespace changes
- [x] Ctrl+F, F3 and Shift+F3 search the text; Ctrl+G goes to a line
- [x] Image changes are shown as pictures, with before and after where both exist
- [x] These keys act only when the viewer has focus, and single-letter keys never fire while typing in a text field
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Changed words are marked only between lines that have enough in common; a line that was replaced altogether is just coloured.
- Go to Line uses the new file's line numbers, or the old one's for a deleted file. It says so when the line isn't in the diff.
- Syntax colours and word marks are remembered. Context lines, entire file and ignored whitespace last until the window closes, and a notice shows while whitespace is ignored, so that changes don't stay hidden unnoticed.
- Pictures are shown for common raster formats up to 50 MiB. An SVG is text to Git, so it keeps its text diff.
- F3 does nothing without a search until ticket 13 adds the difftool.
- Search ignores case and starts again at the other end.
- Syntax colours start afresh at each hunk, so a comment that began above it is coloured as code unless the entire file is shown.
- The viewer can also show a whole file. No panel uses that yet, so only a throwaway check covered it; ticket 12 should test it through the window.
