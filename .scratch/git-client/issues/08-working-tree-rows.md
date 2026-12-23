# 08: Working directory and Commit index rows

Status: ready-for-agent
Blocked by: 06
Spec: ../spec.md (user stories 23)

## What to build

Uncommitted work appears as Working directory and Commit index rows above HEAD, and I can view its diffs like any commit.

## Acceptance criteria

- [ ] Both rows show change counts by kind and update on refresh
- [ ] The Diff tab shows unstaged changes for Working directory, including untracked and conflicted files, and staged changes for Commit index
- [ ] The rows work in a repository with no commits and with a detached HEAD
- [ ] Commands that need a real commit are disabled on these rows
- [ ] Ctrl+\ toggles between these rows and HEAD
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
