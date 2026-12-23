# 05: Main layout and the Commit tab

Status: ready-for-agent
Blocked by: 01
Spec: ../spec.md (user stories 12, 13, 14, 26, 52, 53, 54, 55, 56)

## What to build

The window has the familiar Git Extensions arrangement: left panel, grid above and tabs below. The Commit tab shows the full details of the selected commit.

## Acceptance criteria

- [x] Panels are resizable, and sizes and visibility persist across restarts; Ctrl+Alt+C toggles the left panel
- [x] The Commit tab shows author, committer when different, both dates, full SHA and full message
- [x] Parent and child SHAs are links that select that commit; web addresses in messages open in the browser
- [x] Containing branches and tags, and the nearest tag it derives from, load without delaying the other details
- [x] SHA, message, author and date can be copied from the tab and from the grid's context menu
- [x] The grid marks commits whose message has a body
- [x] Ctrl+0, Ctrl+1 and Ctrl+2 focus the left panel, grid and Commit tab
- [x] Quickly moving through commits never leaves the wrong commit's details showing
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- With nothing selected, the grid selects HEAD when it loads, so the Commit tab is never empty. A refresh keeps the selected commit; scroll position is left to ticket 10.
- The author, date, SHA, parents and children appear at once from the history. The rest follows, and the searches through branches and tags start only after that.
- A message with a body has "…" in a narrow Body column, not in the Message column, which already draws ref labels.
- Only http and https addresses become links, so a commit message can't open local files.
- Copy commands are in the grid's context menu and the tab's own context menu.
- Panel shortcuts are tested with made-up commands registered through the main window, because only F3 in the left panel uses them so far.
- Closing the window used to delete it twice; fixed here.
