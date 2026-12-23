# 11: Filter the revision grid

Status: ready-for-agent
Blocked by: 03, 04
Spec: ../spec.md (user stories 33, 34, 35, 36)

## What to build

I can narrow history by content or by branch, and I can always tell when I'm looking at a filtered view.

## Acceptance criteria

- [ ] Ctrl+I filters by message, author, SHA, path and date range, alone or combined; Ctrl+E focuses the quick filter
- [ ] Ctrl+Shift+A shows all branches, Ctrl+Shift+U only the current branch, and Ctrl+Shift+T branches matching a filter
- [ ] Ctrl+Shift+R toggles remote branches and Ctrl+Alt+T toggles tags
- [ ] An active filter is obvious and can be cleared in one step; Ctrl+Shift+I clears the filter and Ctrl+Shift+H clears only the path
- [ ] The graph doesn't draw misleading direct parent links where commits are omitted
- [ ] Going to a ref whose commit is filtered out explains why and offers to clear the filter
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
