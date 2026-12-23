# 24: Amend, message history and fixup commits

Status: ready-for-agent
Blocked by: 23
Spec: ../spec.md (user stories 103, 104, 106, 110)

## What to build

I can correct my last commit, reuse messages without retyping, and prepare fixup or squash commits.

## Acceptance criteria

- [ ] Amend pre-fills the last message and can change the message, the contents or both
- [ ] Amending a commit already on its remote gives a warning first
- [ ] An unfinished message is kept per repository when the window closes, and cleared after a successful commit
- [ ] Recent messages can be chosen from a list
- [ ] Ctrl+X and Ctrl+Shift+X in the grid create fixup and squash commits for the selected commit from the staged changes, and explain when nothing is staged
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
