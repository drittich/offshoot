# 12: File tree tab

Status: ready-for-agent
Blocked by: 07
Spec: ../spec.md (user stories 69, 70, 71)

## What to build

I can browse every file as it was at the selected commit and read its contents.

## Acceptance criteria

- [ ] The tree matches the selected commit's contents and shows files with the shared viewer and syntax highlighting
- [ ] Large trees load without freezing the window
- [ ] Ctrl+Shift+F finds a file by name in the selected commit; Ctrl+4 focuses the tab
- [ ] Binary files, images, symbolic links and submodules are shown appropriately
- [ ] T on a file in the Diff tab reveals it in the tree, and explains when it doesn't exist at that commit
- [ ] With multiple commits selected, the tree shows the most recently selected one
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
