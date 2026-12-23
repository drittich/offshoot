# 12: File tree tab

Status: ready-for-agent
Blocked by: 07
Spec: ../spec.md (user stories 69, 70, 71)

## What to build

I can browse every file as it was at the selected commit and read its contents.

## Acceptance criteria

- [x] The tree matches the selected commit's contents and shows files with the shared viewer and syntax highlighting
- [x] Large trees load without freezing the window
- [x] Ctrl+Shift+F finds a file by name in the selected commit; Ctrl+4 focuses the tab
- [x] Binary files, images, symbolic links and submodules are shown appropriately
- [x] T on a file in the Diff tab reveals it in the tree, and explains when it doesn't exist at that commit
- [x] With multiple commits selected, the tree shows the most recently selected one
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Working directory and Commit index have no tree. The tab asks for a commit, and T and Find File are disabled.
- Ctrl+Shift+F goes to a search field above the tree. While it has text, a list of matching files takes the tree's place: first those whose name matches, then those whose folder does. Up and Down go through them, Enter shows the chosen one in the tree, and Escape goes back to the file selected before.
- Open folders and the selected path are kept from one commit to the next. If the commit doesn't have that path, the tab says so.
- A file over 1 MiB, or with a line over 50,000 bytes, is shown on request. One over 50 MiB is only described.
- With 100,000 files, loading the tree held up the window for about 10 ms and each letter typed in the search for up to 70 ms. Opening a folder of 50,000 files took about 230 ms.
- T works in the Diff tab's file list, which now has a context menu too.
