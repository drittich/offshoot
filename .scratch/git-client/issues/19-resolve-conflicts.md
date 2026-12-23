# 19: Resolve conflicts

Status: ready-for-agent
Blocked by: 18
Spec: ../spec.md (user stories 96, 97)

## What to build

When an operation stops on conflicts I can see each conflicted file, resolve it and carry on.

## Acceptance criteria

- [ ] Conflicted files are listed with the kind of conflict, including modify/delete and add/add
- [ ] Each file can be opened in the merge tool configured in Git, taken from either side, or marked as resolved
- [ ] The two sides are labelled with their actual branch or commit rather than only ours and theirs
- [ ] Marking a file resolved while it still contains conflict markers gives a warning
- [ ] Once all conflicts are resolved, Continue completes the merge
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
