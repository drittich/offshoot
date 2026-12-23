# 06: Diff tab for a single commit

Status: ready-for-agent
Blocked by: 05
Spec: ../spec.md (user stories 37, 43, 57, 58, 65)

## What to build

Selecting a commit lets me see its changed files and a readable, coloured diff for each one.

## Acceptance criteria

- [x] A commit is compared with its first parent and a root commit with the empty tree; a merge groups files by parent
- [x] The file list is filterable and shows added, modified, deleted and renamed status
- [x] The diff shows old and new line numbers and coloured additions and removals
- [x] Binary, submodule, mode-only and very large changes are described instead of dumped as text; a large text diff can be loaded on request
- [x] Unusual path names, including spaces, newlines and invalid UTF-8, work
- [x] Ctrl+3 focuses the Diff tab; Ctrl+Tab and Ctrl+Shift+Tab move between tabs
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Each group of files has a heading, "Diff with: <parent>", as in the reference image, even when there is only one parent.
- A diff over 1 MiB, or with a line over 50,000 bytes, is described with its line counts and a Load Diff button.
- Conflicted status is left to ticket 08, because a comparison of commits can't have conflicts.
- With several commits selected, the tab shows the latest one, like the Commit tab, until ticket 09 adds comparison.
- Carriage returns are marked only in a diff that mixes line endings. Text that isn't valid UTF-8 is shown with replacement characters.
- Known limit: when a file is moved into or out of a folder with the file's own name (`a` to `a/b`), its diff also contains the other changes in that folder.
