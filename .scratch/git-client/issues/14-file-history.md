# 14: File History window

Status: ready-for-agent
Blocked by: 07, 12
Spec: ../spec.md (user stories 68, 73, 74, 75, 76)

## What to build

From a changed file or the file tree I can open a File History window showing only the commits that touched that file. Its Blame tab is delivered by ticket 15.

## Acceptance criteria

- [ ] H and the context menu open history from both the Diff and File tree tabs
- [ ] The window reuses the revision grid and lists only commits that touched the file, following renames
- [ ] Commit, Diff and View tabs show the selected revision, using the file's name at that revision
- [ ] History works for deleted files and unusual path names
- [ ] The main window stays usable while history loads, and closing the window cancels outstanding work
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
