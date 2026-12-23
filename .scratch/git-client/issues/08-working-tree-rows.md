# 08: Working directory and Commit index rows

Status: ready-for-agent
Blocked by: 06
Spec: ../spec.md (user stories 23)

## What to build

Uncommitted work appears as Working directory and Commit index rows above HEAD, and I can view its diffs like any commit.

## Acceptance criteria

- [x] Both rows show change counts by kind and update on refresh
- [x] The Diff tab shows unstaged changes for Working directory, including untracked and conflicted files, and staged changes for Commit index
- [x] The rows work in a repository with no commits and with a detached HEAD
- [x] Commands that need a real commit are disabled on these rows
- [x] Ctrl+\ toggles between these rows and HEAD
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The rows are always the first two, even when they are clean or HEAD is further down. Their graph line leads to HEAD. They stay while a filter is active.
- Conflicted files count only under Working directory, and their diff is against the current branch's version. Untracked files are listed one by one, without ignored ones.
- Ctrl+\ goes from either row to HEAD, and from any commit to Working directory. Without commits it goes to Working directory.
- A repository without commits starts with Working directory selected. Its explanation stays below the rows.
- The Commit tab is empty on these rows.
- An untracked link to a folder, or an untracked folder that is a repository itself, is described in words, because Git can't show a diff for it.
- For ticket 09: `Comparison` accepts a commit and the working directory, but nothing uses that yet, so it is untested. It leaves out untracked files. The reverse direction isn't supported.
