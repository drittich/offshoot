# 30: Shortcut editor, keyboard audit and theme pass

Status: ready-for-agent
Blocked by: 02, 09, 10, 11, 13, 15, 17, 21, 22, 24, 25, 26, 29, 34, 35, 36
Spec: ../spec.md (user stories 18, 125, 126, 127)

## What to build

All the Git Extensions keys in the spec work where I expect, I can change any of them, and the finished app looks at home in KDE.

## Acceptance criteria

- [ ] Every shortcut in the spec's table works in its context; tests cover keys whose meaning depends on the focused panel
- [ ] All actions are listed in a shortcut editor (reachable from Ctrl+, settings), clashes in the same context are reported, and changes persist
- [ ] Every menu and dialog can be operated by keyboard with a sensible focus order and initial focus
- [ ] The grid, graph, ref labels, diffs and blame are readable in Breeze Light and Breeze Dark, and follow the system font and scaling
- [ ] A manual checklist for appearance and Wayland behaviour is run and its results recorded in this ticket's comments
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
