# 28: Pull

Status: resolved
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

- Quick Pull (Ctrl+Shift+P) merges, unless `pull.rebase` or `branch.<name>.rebase` asks for a rebase. A kind of rebase such as `merges` or `interactive` counts as an ordinary one.
- Corrected after the final review: Quick Pull follows `pull.ff`, then `merge.ff`, with the precedence that `git pull` gives them. With `only` and diverged branches nothing changes, and the pull dialog opens and explains why. What the user chooses there wins, and so does a choice stored for F8. With `false` it always creates a merge commit.
- Deliberately unlike `git pull`: if nothing is configured, diverged branches are merged. Git refuses and asks for a setting.
- Corrected after the final review: a branch that follows another local branch (`branch.<name>.remote` is `.`) can be quick pulled. The pull dialog lists only remotes, and says so for such a branch. Push still treats it as having no upstream.
- F8 does the same until the user ticks "Use this choice for Quick Pull or Fetch from now on" in the pull dialog. The choice applies to all repositories, and the dialog also suggests it.
- If a quick pull isn't possible, the pull dialog opens and says why: no upstream, detached HEAD, a branch without commits, no working tree, or something unfinished. Except without an upstream, only a fetch can then be chosen. Pulling doesn't set an upstream.
- The fetch and the merge or rebase are two steps, and only the fetch can be cancelled. If the window is closed or another branch is checked out during the fetch, nothing is merged or rebased.
- Pulling from the upstream fetches everything from that remote, as `git pull` does. Pulling another branch fetches only that one.
- A rebase starts without a preview, unless there are uncommitted changes, merge commits would be flattened, or the remote branch was rewritten. In the last case, commits removed there would come back, and the preview says so. `git pull --rebase` would leave them out by itself; the app doesn't yet.
- Uncommitted changes block a rebase, which the preview explains with the files. If the branch only has to move forward, it is fast-forwarded instead, which unrelated changes don't prevent. If changes are in the way of a merge, Git's message with the files is shown, and what was fetched stays.
