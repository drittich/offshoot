# 20: Rebase the current branch

Status: ready-for-agent
Blocked by: 19
Spec: ../spec.md (user stories 92, 95, 97)

## What to build

I can rebase the current branch onto a selected commit and work through any conflicts.

## Acceptance criteria

- [x] Ctrl+Shift+E and the commit menu start a rebase after showing what will be moved and where
- [x] The unfinished-operation notice shows progress and offers Continue, Skip and Abort
- [x] Conflict sides are labelled correctly even though rebase reverses ours and theirs
- [x] Uncommitted changes that prevent a rebase are explained; nothing is stashed automatically
- [x] A rebase started on the command line is recognised, and aborting restores the original branch
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- The preview lists the commits to be moved, those left out because the target already has the same changes, and whether merge commits are flattened. Escape or Cancel leaves everything as it was. The command needs a selected commit other than HEAD's and a checked-out branch.
- Uncommitted changes to tracked files are listed in the preview, and Rebase is disabled. The user's `rebase.autoStash`, `rebase.rebaseMerges` and `rebase.updateRefs` settings are overridden, so nothing is stashed, merges are flattened and other branches don't move.
- Git silently drops a commit when nothing is left of its changes. The message at the end lists these and the skipped ones. Commits are matched by author, date and subject, so one that was committed by hand with a new subject during the rebase is listed wrongly. For a rebase started with `--apply`, nothing is listed, but Git stops at empty commits there.
- Skip and Abort ask first, and do nothing if the rebase has gone on in the meantime. Skip isn't offered where Git wouldn't leave the commit out: at an `edit` step, or when an untracked file is in the way.
- Conflict sides were already labelled by ticket 19. The tests now also check them for a rebase started in the app.
