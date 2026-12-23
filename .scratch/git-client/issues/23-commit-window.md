# 23: Commit window

Status: ready-for-agent
Blocked by: 08, 16
Spec: ../spec.md (user stories 98, 99, 102, 105, 107, 108, 109)

## What to build

I can open a Commit window, choose which files to include, write a message and commit. The Commit & Push button is delivered by ticket 29.

## Acceptance criteria

- [ ] Ctrl+Space opens the window with unstaged files, staged files, a diff and a message box; Ctrl+1 to Ctrl+4 focus them
- [ ] Selected files (S and U) or all files (Ctrl+S) can be staged and unstaged, including untracked, deleted and renamed files
- [ ] Untracked files can be added to the ignore file
- [ ] Committing respects hooks, signing settings and the commit template, and works for a repository's first commit
- [ ] A failing hook shows its output and keeps the message and staging
- [ ] A detached HEAD is clearly flagged; empty messages and nothing staged are handled
- [ ] Ctrl+N and Ctrl+P move between files, F5 refreshes, and the main grid updates after a commit
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
