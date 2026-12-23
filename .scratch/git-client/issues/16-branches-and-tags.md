# 16: Create, rename and delete branches and tags

Status: ready-for-agent
Blocked by: 04, 05
Spec: ../spec.md (user stories 16, 51, 87, 88, 89, 90, 128, 129, 130)

## What to build

I can manage branches and tags from the grid and left panel. This is the first ticket that changes a repository, so it also establishes how every action is run, confirmed, reported and refreshed.

## Acceptance criteria

- [x] Ctrl+B creates a branch at the selected commit, optionally checking it out; F2 renames and Delete deletes a branch
- [x] Ctrl+T creates a lightweight or annotated tag; tags can be deleted
- [x] Invalid or existing names are explained before the command runs
- [x] Deleting an unmerged branch needs a confirmation that states what will be lost; the current branch can't be deleted
- [x] The commit menu and each kind of ref in the left panel offer only the actions that apply; the rest are disabled
- [x] Only one state-changing command runs at a time per repository, and the view refreshes afterwards, whether it succeeded or failed
- [x] A failure shows the Git command and its full output; an existing lock file is reported, never deleted
- [x] Destructive confirmations default to Cancel, and cancelling leaves the repository unchanged
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Every deletion asks first, including merged branches and tags, because Delete is easy to press by accident. The confirmation lists the commits that no other branch or tag has, or says that none will be lost.
- "Unmerged" therefore means that commits would be lost, not Git's narrower "not merged into HEAD or the upstream". Commits held only by a stash count as lost.
- A branch checked out in another worktree can't be deleted either, because Git refuses it.
- In the grid, F2 and Delete act on the only branch or tag on the selected commit, or offer a menu if there are several. In the commit menu they are always submenus.
- If the new branch can't be checked out because of uncommitted changes, it isn't created and Git's explanation is shown. Ticket 17 adds the choices for uncommitted changes.
- A lightweight tag stays lightweight even if `tag.gpgSign` is set. Annotated tags follow the signing settings.
- Failures of actions open a dialog instead of the banner, because hooks can print a lot. Failed reads still use the banner.
- Closing the window during a change waits for it to finish. If the change fails, the window stays open to show why.
- Deleting a remote branch is disabled until ticket 29.
