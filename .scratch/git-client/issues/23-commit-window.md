# 23: Commit window

Status: resolved
Blocked by: 08, 16
Spec: ../spec.md (user stories 98, 99, 102, 105, 107, 108, 109)

## What to build

I can open a Commit window, choose which files to include, write a message and commit. The Commit & Push button is delivered by ticket 29.

## Acceptance criteria

- [x] Ctrl+Space opens the window with unstaged files, staged files, a diff and a message box; Ctrl+1 to Ctrl+4 focus them
- [x] Selected files (S and U) or all files (Ctrl+S) can be staged and unstaged, including untracked, deleted and renamed files
- [x] Untracked files can be added to the ignore file
- [x] Committing respects hooks, signing settings and the commit template, and works for a repository's first commit
- [x] A failing hook shows its output and keeps the message and staging
- [x] A detached HEAD is clearly flagged; empty messages and nothing staged are handled
- [x] Ctrl+N and Ctrl+P move between files, F5 refreshes, and the main grid updates after a commit
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The window closes after a successful commit. While Git is still committing, it stays open, because the message is needed if a hook fails.
- Corrected after the final review: nothing is committed if HEAD isn't where the window showed it, for example because another branch was checked out in a terminal. The message stays, and the window then shows the present branch. The same goes for fixup and squash commits.
- Ctrl+Enter commits, as in Git Extensions; the spec's table doesn't list it. The Commit button is disabled when nothing is staged, the message is empty or still the template, or files are in conflict, and the reason is shown beside it. A merge can be committed without staged changes.
- Stage All and Unstage All take the files shown, so a filter narrows them. Stage All leaves out files in conflict. Staging such a file by itself marks it as resolved, as in Git.
- The template's comment lines are shown but not committed, unless `commit.cleanup` keeps them. Other lines that start with # are part of the message, so "#12 is fixed" works.
- Add to .gitignore adds the exact path to the file in the root folder.
- Ctrl+N and Ctrl+P stay within the list whose file is shown.
- For ticket 24: until it keeps unfinished messages, closing the window or the repository drops the message without asking, even if a commit that is still running then fails.
- The message prepared by Git for a merge or squash isn't filled in; tickets 18 and 19 can add that.
- Known limit: each stage or unstage refreshes everything, including the history, as any change by the app does. The Commit window doesn't wait for the history.
- Known limit: a local command can't be cancelled, so a commit hook that hangs has to be ended outside the app. Until then the app makes no other changes. Fetch, pull and push can be cancelled.
