# 28: Pull

Status: ready-for-agent
Blocked by: 19, 20, 27
Spec: ../spec.md (user stories 115, 117)

## What to build

I can bring remote changes into the current branch by merge or rebase.

## Acceptance criteria

- [x] Ctrl+Down opens a pull dialog with remote, branch and merge, rebase or fetch-only choices
- [x] Ctrl+Shift+P quick-pulls from the configured upstream; F8 runs the quick pull or fetch default
- [x] Conflicts go through the existing notice and resolution flow for both merge and rebase
- [x] Missing upstream, detached HEAD and blocking uncommitted changes are explained
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Quick Pull (Ctrl+Shift+P) merges, unless `pull.rebase` or `branch.<name>.rebase` asks for a rebase. A kind of rebase such as `merges` or `interactive` counts as an ordinary one. `pull.ff` isn't used, so diverged branches get a merge commit even with `pull.ff=only`.
- F8 does the same until the user ticks "Use this choice for Quick Pull or Fetch from now on" in the pull dialog. The choice applies to all repositories, and the dialog also suggests it.
- If a quick pull isn't possible, the pull dialog opens and says why: no upstream, detached HEAD, a branch without commits, no working tree, or something unfinished. Except without an upstream, only a fetch can then be chosen. Pulling doesn't set an upstream.
- The fetch and the merge or rebase are two steps, and only the fetch can be cancelled. If the window is closed or another branch is checked out during the fetch, nothing is merged or rebased.
- Pulling from the upstream fetches everything from that remote, as `git pull` does. Pulling another branch fetches only that one.
- A rebase starts without a preview, unless there are uncommitted changes, merge commits would be flattened, or the remote branch was rewritten. In the last case, commits removed there would come back, and the preview says so. `git pull --rebase` would leave them out by itself; the app doesn't yet.
- Uncommitted changes block a rebase, which the preview explains with the files. If the branch only has to move forward, it is fast-forwarded instead, which unrelated changes don't prevent. If changes are in the way of a merge, Git's message with the files is shown, and what was fetched stays.
