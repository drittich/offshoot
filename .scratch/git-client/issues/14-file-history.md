# 14: File History window

Status: ready-for-agent
Blocked by: 07, 12
Spec: ../spec.md (user stories 68, 73, 74, 75, 76)

## What to build

From a changed file or the file tree I can open a File History window showing only the commits that touched that file. Its Blame tab is delivered by ticket 15.

## Acceptance criteria

- [x] H and the context menu open history from both the Diff and File tree tabs
- [x] The window reuses the revision grid and lists only commits that touched the file, following renames
- [x] Commit, Diff and View tabs show the selected revision, using the file's name at that revision
- [x] History works for deleted files and unusual path names
- [x] The main window stays usable while history loads, and closing the window cancels outstanding work
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The history covers the current branch, including changes and renames made after the revision the window was opened from. If that revision isn't in the current branch, the history ends at it.
- An unrelated file that had one of the names at another time is left out, and so is the original of a copied file. If a file was deleted or renamed and another was later added under the same name, the history of the later one includes the earlier one, as in Git.
- The graph draws lines only between a commit and its real parents. Where commits in between didn't change the file, there is no line, as in a filtered grid.
- For a merge, the Diff tab lists the file once for each parent. For a commit that deleted the file, the View tab says so.
- Uncommitted changes open the history of the committed file. H is disabled for a file that no commit has yet, and for folders.
- A parent link in the Commit tab goes to the main window if that commit didn't change the file.
- The window opens on the Diff tab. Ctrl+1 goes to the commits and Ctrl+2 to Ctrl+4 to the tabs; the spec has no keys for this window. Ctrl+5 is free for Blame.
- History appears when the search has finished, not row by row. The Git commands for a renamed file in a generated repository of 100,000 commits took about 7 seconds together, run by hand at a load average of about 60.
- If a file's rename is staged and it then has further unstaged changes, H on the Working directory row finds nothing, because HEAD doesn't have the new name. H on the Commit index row works.
