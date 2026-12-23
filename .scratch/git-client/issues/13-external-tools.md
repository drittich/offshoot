# 13: Open files and the repository in external tools

Status: ready-for-agent
Blocked by: 06, 12
Spec: ../spec.md (user stories 67, 72, 131)

## What to build

I can hand a file to my difftool or editor, save an old version, or open a terminal at the repository.

## Acceptance criteria

- [ ] F3 in the file list opens the difftool configured in Git, for commits and for uncommitted changes
- [ ] F4 edits the working copy; it is disabled when there isn't one
- [ ] A file from a commit can be saved to disk, or opened as a temporary file with Ctrl+F3
- [ ] Ctrl+G in the main window opens a terminal at the repository root, while in the viewer it still goes to a line
- [ ] A missing or failing tool gives a useful message; external tools never block the window
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
