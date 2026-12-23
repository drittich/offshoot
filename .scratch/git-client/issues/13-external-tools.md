# 13: Open files and the repository in external tools

Status: ready-for-agent
Blocked by: 06, 12
Spec: ../spec.md (user stories 67, 72, 131)

## What to build

I can hand a file to my difftool or editor, save an old version, or open a terminal at the repository.

## Acceptance criteria

- [x] F3 in the file list opens the difftool configured in Git, for commits and for uncommitted changes
- [x] F4 edits the working copy; it is disabled when there isn't one
- [x] A file from a commit can be saved to disk, or opened as a temporary file with Ctrl+F3
- [x] Ctrl+G in the main window opens a terminal at the repository root, while in the viewer it still goes to a line
- [x] A missing or failing tool gives a useful message; external tools never block the window
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- F3 shows exactly what the Diff tab compares, including staged, untracked and conflicted files and swapped comparisons. It uses `diff.guitool` if set, otherwise `diff.tool`. With neither (nor their merge counterparts) set, the app says so, because Git would pick any tool it finds, even one that needs a terminal. A bare repository has no difftool.
- F3 in the diff viewer opens the difftool while there is no search. The File tree tab has no difftool, because it compares nothing.
- F4 opens the default application for the file's type. If that doesn't edit text and the file is text, such as a web page, the default text editor opens instead. Git's own `core.editor` isn't used, because it usually needs a terminal.
- For a deleted file, Ctrl+F3 and Save As give the version that was deleted. Staged versions work too; unstaged files, links and submodules have no stored version to open.
- Both write the file as a checkout would, with its line endings and Git LFS contents. A temporary file is read-only, and the app doesn't delete it, because it can't tell when it is no longer needed.
- The terminal is the one chosen in the desktop's settings, otherwise Konsole or another that is installed.
- A program that fails within ten seconds is reported with what it printed. After that, how it ends isn't reported. A difftool that fails without printing anything isn't either, because several tools report differences that way.
- Programs stay open when the app closes.
- The same commands work in the Commit window's lists and in the Diff tab of the File History window.
- F in both file lists filters the grid by the selected file. It was in the spec, but in no ticket.
- KDE's own library for starting applications (KIO) wasn't used: on the developer's machine its version doesn't match the other KDE libraries, so CMake rejects it.
