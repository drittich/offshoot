# 11: Filter the revision grid

Status: resolved
Blocked by: 03, 04
Spec: ../spec.md (user stories 33, 34, 35, 36)

## What to build

I can narrow history by content or by branch, and I can always tell when I'm looking at a filtered view.

## Acceptance criteria

- [x] Ctrl+I filters by message, author, SHA, path and date range, alone or combined; Ctrl+E focuses the quick filter
- [x] Ctrl+Shift+A shows all branches, Ctrl+Shift+U only the current branch, and Ctrl+Shift+T branches matching a filter
- [x] Ctrl+Shift+R toggles remote branches and Ctrl+Alt+T toggles tags
- [x] An active filter is obvious and can be cleared in one step; Ctrl+Shift+I clears the filter and Ctrl+Shift+H clears only the path
- [x] The graph doesn't draw misleading direct parent links where commits are omitted
- [x] Going to a ref whose commit is filtered out explains why and offers to clear the filter
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The filter field above the grid (Ctrl+E) searches messages. It applies on Enter or when it loses focus. Ctrl+I has the other conditions.
- Text matches literally, ignoring case, and conditions must all hold. The author condition also searches email addresses. A path is literal too, without wildcards, and renames aren't followed.
- Dates are the author's, like the grid's Date column. Git's own date options use the committer's, so the app checks dates itself, and the start of a SHA, which Git can't search for.
- Hiding remote branches or tags hides their labels and the commits only they lead to. That counts as a filter, as does showing fewer branches, so the notice says so and Clear Filter undoes it.
- Branches Matching takes several parts separated by spaces. A part with a wildcard must match the whole name; for remote branches the remote's name may be left out. Branch names are case-sensitive.
- The filter is dropped when another repository opens and isn't remembered across restarts.
- Going to a commit that is left out turns the notice into an explanation, and its Clear Filter button then goes to that commit.
- Results that can have gaps appear once the search finishes, because of the lanes that missing parents would hold.
- While a filter is active, the Commit tab lists only the children that are shown.
- Filtering 100,000 commits (`cmake --build build --target benchmark`), optimised build, load average 18 to 24, three runs each. The window stays responsive while Git searches.

  | Filter | Commits found | Shown after | Longest freeze |
  | --- | --- | --- | --- |
  | Message | 111 | 603, 630 and 941 ms | 22 ms |
  | Message that all commits match | 100,000 | 910, 891 and 853 ms | 95 ms |
  | Path of a folder | 4,000 | 922, 915 and 925 ms | 31 ms |

  Each generated commit changes one small file, so a path filter will take longer in a real repository with large folders.
