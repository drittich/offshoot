# 06: Diff tab for a single commit

Status: ready-for-agent
Blocked by: 05
Spec: ../spec.md (user stories 37, 43, 57, 58, 65)

## What to build

Selecting a commit lets me see its changed files and a readable, coloured diff for each one.

## Acceptance criteria

- [ ] A commit is compared with its first parent and a root commit with the empty tree; a merge groups files by parent
- [ ] The file list is filterable and shows added, modified, deleted and renamed status
- [ ] The diff shows old and new line numbers and coloured additions and removals
- [ ] Binary, submodule, mode-only and very large changes are described instead of dumped as text; a large text diff can be loaded on request
- [ ] Unusual path names, including spaces, newlines and invalid UTF-8, work
- [ ] Ctrl+3 focuses the Diff tab; Ctrl+Tab and Ctrl+Shift+Tab move between tabs
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
