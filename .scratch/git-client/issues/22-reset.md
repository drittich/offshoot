# 22: Reset the current branch

Status: ready-for-agent
Blocked by: 08, 16
Spec: ../spec.md (user stories 94)

## What to build

I can move the current branch to a selected commit, understanding what each reset mode will do.

## Acceptance criteria

- [ ] The commit menu opens a dialog that explains soft, mixed and hard modes
- [ ] The dialog states which commits leave the branch and, for hard mode, which uncommitted changes will be lost
- [ ] Hard reset needs a further confirmation that defaults to Cancel; cancelling changes nothing
- [ ] With a detached HEAD the wording makes clear that no branch is being moved
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
