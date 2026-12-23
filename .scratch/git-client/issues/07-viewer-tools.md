# 07: Diff viewer reading tools

Status: ready-for-agent
Blocked by: 06
Spec: ../spec.md (user stories 59, 60, 61, 62, 63, 64, 66)

## What to build

The text and diff viewer helps me read and move around: word-level highlights, syntax colouring, search, change navigation and context control.

## Acceptance criteria

- [ ] Changed words are highlighted within lines (Ctrl+D toggles); syntax highlighting can be toggled with X
- [ ] Alt+Down and Alt+Up move between changes
- [ ] Ctrl++ and Ctrl+- change context lines, Ctrl+E shows the entire file, and Ctrl+Shift+W ignores whitespace changes
- [ ] Ctrl+F, F3 and Shift+F3 search the text; Ctrl+G goes to a line
- [ ] Image changes are shown as pictures, with before and after where both exist
- [ ] These keys act only when the viewer has focus, and single-letter keys never fire while typing in a text field
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
