# 19: Resolve conflicts

Status: ready-for-agent
Blocked by: 18
Spec: ../spec.md (user stories 96, 97)

## What to build

When an operation stops on conflicts I can see each conflicted file, resolve it and carry on.

## Acceptance criteria

- [x] Conflicted files are listed with the kind of conflict, including modify/delete and add/add
- [x] Each file can be opened in the merge tool configured in Git, taken from either side, or marked as resolved
- [x] The two sides are labelled with their actual branch or commit rather than only ours and theirs
- [x] Marking a file resolved while it still contains conflict markers gives a warning
- [x] Once all conflicts are resolved, Continue completes the merge
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- "Resolve Conflicts…" in the notice and the Commands menu opens a window for any operation, not only merges. Until tickets 20 and 21, the others still have to be continued on the command line.
- The sides are called by branch, commit or stash. During a rebase, the first is the branch being rebased onto and the second the user's own commit, and the window says so.
- Using one side always asks first, because it also replaces edits made to the file since. It works on several files at once, and names those it will delete.
- The merge tool needs an ordinary file on both sides, so it is disabled for modify/delete conflicts, links and submodules. If none is configured, the window says how to set one. While it is open, other changes are disabled, and closing the app waits for it.
- The marker warning also appears when a file in conflict is staged in the Commit window. It isn't repeated for a file that the merge tool itself has settled.
- If both sides renamed the same file differently, Git leaves its own mixture in each new file, so the side that has the file can't be used as it is. If both sides renamed different files to one name, a side's version can contain conflict markers from Git, and using it doesn't warn.
- For a submodule, only the recorded commit changes, not the submodule's files.
- Resolving can't be undone in the app. `git checkout --merge -- <file>` brings the conflict back until the merge is committed.
- Unfinished operations are now recognised in one place. As a result, a checkout is also refused between two commits of a cherry-pick or revert series.
