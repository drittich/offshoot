# 15: Blame

Status: ready-for-agent
Blocked by: 14
Spec: ../spec.md (user stories 68, 73, 76, 77, 78, 79, 80, 81)

## What to build

I can see who last changed each line of a file and why, and trace further back when that change isn't the interesting one.

## Acceptance criteria

- [x] The File History window has a Blame tab; B and the context menu open it from the Diff and File tree tabs
- [x] Author, date and commit appear beside each block of lines, and hovering shows the commit message
- [x] A blamed line can take me to its commit in the main grid
- [x] I can blame the revision before a line's commit; this is disabled at the root and correct across a rename
- [x] Options ignore whitespace and detect moved or copied lines
- [x] Uncommitted lines are identified when blaming the working copy
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- B on an uncommitted change, in the Working directory or the Commit index row, blames the file on disk. Git doesn't tell staged from unstaged lines there. The Working Directory button switches to it from any commit, and selecting a commit switches back.
- B is disabled where H is: for folders, and for a file that no commit has yet. For a commit that deleted the file, the tab says so.
- In the Blame tab, B goes to the file as it was before the current line's commit and to that line there, and Alt+Left goes back. Enter shows the commit in the main window. The spec has no keys for these.
- That earlier version isn't always a commit in the list above, so the selection there doesn't change. The tab names the file and the commit it shows.
- "Previous revision" is disabled for lines that have no earlier version, which includes those of a file's first commit even if that isn't the root.
- Whitespace changes are ignored by default, as in Git Extensions. Moved and copied lines aren't looked for by default, because that is slower. The options are remembered.
- The file appears first, and the commits beside it when Git has finished. Going to another commit or tab, changing an option or closing the window stops Git. There is no separate Cancel button.
- Git's `blame.ignoreRevsFile` setting applies. If it names a missing file, blame fails and the message says so.
