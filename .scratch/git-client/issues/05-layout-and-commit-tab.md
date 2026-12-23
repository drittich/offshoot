# 05: Main layout and the Commit tab

Status: ready-for-agent
Blocked by: 01
Spec: ../spec.md (user stories 12, 13, 14, 26, 52, 53, 54, 55, 56)

## What to build

The window has the familiar Git Extensions arrangement: left panel, grid above and tabs below. The Commit tab shows the full details of the selected commit.

## Acceptance criteria

- [ ] Panels are resizable, and sizes and visibility persist across restarts; Ctrl+Alt+C toggles the left panel
- [ ] The Commit tab shows author, committer when different, both dates, full SHA and full message
- [ ] Parent and child SHAs are links that select that commit; web addresses in messages open in the browser
- [ ] Containing branches and tags, and the nearest tag it derives from, load without delaying the other details
- [ ] SHA, message, author and date can be copied from the tab and from the grid's context menu
- [ ] The grid marks commits whose message has a body
- [ ] Ctrl+0, Ctrl+1 and Ctrl+2 focus the left panel, grid and Commit tab
- [ ] Quickly moving through commits never leaves the wrong commit's details showing
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
