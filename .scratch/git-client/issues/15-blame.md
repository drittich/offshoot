# 15: Blame

Status: ready-for-agent
Blocked by: 14
Spec: ../spec.md (user stories 68, 73, 76, 77, 78, 79, 80, 81)

## What to build

I can see who last changed each line of a file and why, and trace further back when that change isn't the interesting one.

## Acceptance criteria

- [ ] The File History window has a Blame tab; B and the context menu open it from the Diff and File tree tabs
- [ ] Author, date and commit appear beside each block of lines, and hovering shows the commit message
- [ ] A blamed line can take me to its commit in the main grid
- [ ] I can blame the revision before a line's commit; this is disabled at the root and correct across a rename
- [ ] Options ignore whitespace and detect moved or copied lines
- [ ] Uncommitted lines are identified when blaming the working copy
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
