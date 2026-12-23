# 29: Push

Status: ready-for-agent
Blocked by: 23, 27, 28
Spec: ../spec.md (user stories 105, 116, 117, 118, 119, 120, 124)

## What to build

I can publish branches and tags, recover from a rejected push, and remove remote branches.

## Acceptance criteria

- [ ] Ctrl+Up opens a push dialog for remote, branch and optional tags; Ctrl+Shift+Up quick-pushes to the upstream
- [ ] Pushing a branch with no upstream offers to set one
- [ ] A rejected push is explained and offers to pull first
- [ ] Force push always uses lease protection and needs confirmation; a failed lease leaves the remote unchanged
- [ ] Deleting a remote branch needs a confirmation naming the remote and branch
- [ ] The Commit window gains Commit & Push; if the push fails, the commit is kept and the failure is clear
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
