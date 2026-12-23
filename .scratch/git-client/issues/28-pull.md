# 28: Pull

Status: ready-for-agent
Blocked by: 19, 20, 27
Spec: ../spec.md (user stories 115, 117)

## What to build

I can bring remote changes into the current branch by merge or rebase.

## Acceptance criteria

- [ ] Ctrl+Down opens a pull dialog with remote, branch and merge, rebase or fetch-only choices
- [ ] Ctrl+Shift+P quick-pulls from the configured upstream; F8 runs the quick pull or fetch default
- [ ] Conflicts go through the existing notice and resolution flow for both merge and rebase
- [ ] Missing upstream, detached HEAD and blocking uncommitted changes are explained
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
