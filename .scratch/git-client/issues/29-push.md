# 29: Push

Status: resolved
Blocked by: 23, 27, 28
Spec: ../spec.md (user stories 105, 116, 117, 118, 119, 120, 124)

## What to build

I can publish branches and tags, recover from a rejected push, and remove remote branches.

## Acceptance criteria

- [x] Ctrl+Up opens a push dialog for remote, branch and optional tags; Ctrl+Shift+Up quick-pushes to the upstream
- [x] Pushing a branch with no upstream offers to set one
- [x] A rejected push is explained and offers to pull first
- [x] Force push always uses lease protection and needs confirmation; a failed lease leaves the remote unchanged
- [x] Deleting a remote branch needs a confirmation naming the remote and branch
- [x] The Commit window gains Commit & Push; if the push fails, the commit is kept and the failure is clear
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Corrected after the final review: if the main window is closed during Commit & Push, it closes only after the push. It stays open if the push fails or the push dialog has to ask something.
- Quick Push opens the push dialog instead, and says why, if there is no upstream, HEAD is detached, or the upstream no longer exists. It does the same if the upstream has another name than the branch, unless `push.default` is `upstream`: Git makes a branch started from `origin/main` follow that, and a push would add its commits to `main`.
- The dialog suggests the upstream, else a branch of the same name. It says if the remote doesn't have the branch yet. "Use as the upstream" is ticked if there is none.
- `remote.pushDefault` and `branch.<name>.pushRemote` aren't used. The spec says that quick push uses the upstream.
- Only what the dialog says is pushed, whatever `push.followTags`, `push.default`, `remote.<name>.push` or `remote.<name>.mirror` say. A commit that needs an unpushed submodule commit is refused; push the submodule first. A mirror whose name contains "=" can't be pushed to, because Git offers no way to override its setting.
- With tags, the remote takes everything or nothing. A tag that the remote has with another target is explained and never replaced.
- After a rejection, "Pull" merges or rebases as Git is configured, but doesn't push again, so the result can be looked at first. For a branch that isn't checked out, only the explanation is shown.
- Force push is an option in the push dialog, available if the remote branch was fetched. The confirmation lists the commits that will be removed. Nothing happens if either branch has moved since then, even if a fetch has already brought the new commits here.
- A remote branch is deleted with Delete or the context menu in the left panel, not from the grid. If it has changed since the last fetch, it stays. If it was already deleted, only the entry here is removed.
- A cancelled push may have reached the remote, and the message says so.
- Commit & Push has no shortcut. It is disabled without a remote or with a detached HEAD. After an amend it never forces: the push is rejected if the old commit was already pushed, and the explanation mentions the force push.
