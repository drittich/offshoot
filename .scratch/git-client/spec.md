# Git client for Fedora KDE

Status: ready-for-agent

## Problem Statement

I am used to a certain kind of Git client: a commit graph with panels around it, right-click menus and keyboard shortcuts for everything. The Git clients that are available on my Fedora KDE desktop arrange things differently and use different keys. I want to browse history, compare commits, trace who changed a line, manage branches, commit and sync without relearning a tool or dropping to the command line for routine work.

## Solution

A native KDE desktop application with that panel layout and those keys:

- A left panel with a searchable tree of branches, remotes, tags and stashes.
- A revision grid with the commit graph, ref labels, message, author, date and short SHA.
- Below the grid, three tabs: Commit, Diff and File tree.
- A separate File History window with Commit, Diff, View and Blame tabs.
- A separate Commit window for staging and committing.
- Commands to check out, branch, merge, rebase, stash, fetch, pull and push, available from the menus, toolbar, context menus and keyboard.

The reference images in the repo's examples folder are the guide for layout. The Console and Build Report tabs shown there are deliberately omitted.

## User Stories

### Opening repositories

1. As a developer, I want to open an existing local repository with a folder picker (Ctrl+O), so that I can start working with it.
2. As a developer, I want to open a repository by passing its path on the command line, so that I can launch the app from a terminal.
3. As a developer, I want opening a subfolder of a repository to open the containing repository, so that I don't have to find its root.
4. As a developer, I want a clear message when the folder isn't a Git repository, so that I know why it didn't open.
5. As a developer, I want a list of recent repositories, so that I can switch between projects quickly.
6. As a developer, I want recent repositories that no longer exist to be reported and removable, so that the list stays useful.
7. As a developer, I want the last repository reopened at startup, so that I can resume where I left off.
8. As a developer, I want to close the current repository (Ctrl+W) and return to the start view, so that I can pick another.
9. As a developer, I want the window title to show the repository and current branch, so that I can tell windows apart.
10. As a developer, I want to open linked worktrees and repositories whose HEAD is detached, so that these normal states work.
11. As a developer, I want a new repository with no commits to open with an explanatory empty state, so that I can make the first commit.

### Layout and refresh

12. As a user, I want the left panel, revision grid and lower tabs in their familiar positions, so that I don't have to relearn the layout.
13. As a developer, I want to resize panels and have sizes remembered, so that the window suits my screen.
14. As a developer, I want to toggle the left panel (Ctrl+Alt+C), so that I can give the grid more room.
15. As a developer, I want to refresh (F5), so that I can see changes made outside the app.
16. As a developer, I want the view to refresh after any command the app runs, so that it is never stale after my own action.
17. As a developer, I want selection and scroll position kept across a refresh when the commit still exists, so that I don't lose my place.
18. As a KDE user, I want the app to follow my colour scheme, including dark themes, fonts and icons, so that it looks native.

### Revision grid

19. As a developer, I want to see commits with message subject, author, date and short SHA, so that I can scan history.
20. As a developer, I want a coloured graph showing branches and merges, so that I can understand how history fits together.
21. As a developer, I want local branches, remote branches and tags shown as visually distinct labels on their commits, so that I can see where refs point.
22. As a developer, I want the current branch clearly marked, so that I know what is checked out.
23. As a developer, I want Working directory and Commit index rows above HEAD with change counts, so that I can see and inspect uncommitted work.
24. As a developer, I want commits by the selected commit's author highlighted, so that I can spot related work.
25. As a developer, I want to toggle between relative and absolute dates, so that I can use whichever suits the task.
26. As a developer, I want an indicator when a commit message has a body, so that I know there is more to read.
27. As a developer, I want to scroll a very large history without the window freezing, so that big repositories are usable.
28. As a developer, I want to go to a commit by SHA or ref name (Ctrl+Shift+G), so that I can jump to it.
29. As a developer, I want to move to the parent (Ctrl+P) or child (Ctrl+N) of a commit, so that I can walk history.
30. As a developer, I want to move back and forward through previously selected commits (Alt+Left, Alt+Right), so that I can retrace my steps.
31. As a developer, I want to jump to the checked-out commit (Ctrl+Shift+C), so that I can return to where I am.
32. As a developer, I want typing in the grid to quick-search messages and authors, with next and previous matches on Alt+Down and Alt+Up, so that I can find a commit without a dialog.
33. As a developer, I want to filter commits by message, author, SHA, path and date range (Ctrl+I), so that I can narrow history.
34. As a developer, I want to show all branches, only the current branch, or branches matching a filter, so that I can control how much I see.
35. As a developer, I want an obvious sign that a filter is active and a quick way to clear it, so that I don't mistake a filtered view for the full history.
36. As a developer, I want to toggle remote branches and tags, so that I can reduce clutter.

### Comparing commits

37. As a developer, I want selecting one commit to show its changes against its first parent, so that I can see what it did.
38. As a developer, I want to Ctrl+click a second commit to see the diff between the two, so that I can compare any two points.
39. As a developer, I want the two compared commits identified with their direction, so that I know which side is older or the base.
40. As a developer, I want to swap the direction of a comparison, so that I can view it the other way round.
41. As a developer, I want to compare a commit with the working directory (Ctrl+D), so that I can see how my files differ from it.
42. As a developer, I want to mark a commit as the comparison base (Ctrl+L) and compare another to it (Ctrl+R), so that I can compare distant commits.
43. As a developer, I want a merge commit's changes grouped by parent, so that I can see what each side contributed.
44. As a developer, I want selecting more than two commits to be handled predictably, so that I'm never shown a misleading diff.

### Left panel

45. As a developer, I want local branches, remotes with their branches, tags and stashes in one tree with counts, so that I can see every ref.
46. As a developer, I want branch names containing slashes grouped into folders, so that long lists are manageable.
47. As a developer, I want to search the tree, so that I can find a ref by part of its name.
48. As a developer, I want selecting a ref to select its commit in the grid, so that I can navigate by branch or tag.
49. As a developer, I want ahead and behind counts on local branches that track a remote, so that I can see what needs syncing.
50. As a developer, I want to double-click a local branch to check it out, so that switching is fast.
51. As a developer, I want a context menu on each kind of ref with the actions that apply to it, so that I can act from the tree.

### Commit tab

52. As a developer, I want to see the author, committer where different, author date, commit date, full SHA and full message, so that I have the complete record.
53. As a developer, I want parent and child SHAs as links, so that I can navigate from the details.
54. As a developer, I want to see which branches and tags contain the commit and the nearest tag it derives from, so that I know where it has landed.
55. As a developer, I want web addresses in messages to be clickable, so that I can open related issues.
56. As a developer, I want to copy the SHA, message, author or date, so that I can paste them elsewhere.

### Diff tab

57. As a developer, I want a filterable list of changed files with added, modified, deleted, renamed and conflicted status, so that I can find the file I care about.
58. As a developer, I want the selected file's diff with both line-number columns and coloured additions and removals, so that I can read changes easily.
59. As a developer, I want changed words highlighted within lines, so that small edits stand out.
60. As a developer, I want syntax highlighting that I can turn off, so that code is easier to read.
61. As a developer, I want to jump between changes (Alt+Down, Alt+Up), so that I can review quickly.
62. As a developer, I want to change the number of context lines or show the entire file, so that I can see the surroundings.
63. As a developer, I want to ignore whitespace changes, so that reformatting doesn't hide real edits.
64. As a developer, I want to find text (Ctrl+F, F3, Shift+F3) and go to a line (Ctrl+G) in the viewer, so that I can navigate long files.
65. As a developer, I want binary, submodule, mode-only and very large changes described rather than dumped as raw text, so that the app stays readable and responsive.
66. As a developer, I want images shown as pictures, so that I can inspect them.
67. As a developer, I want to open a file in my configured Git difftool (F3), so that I can use a specialist tool.
68. As a developer, I want to open history (H), blame (B) or the file tree (T) for a changed file, so that I can investigate it.

### File tree tab

69. As a developer, I want to browse every file as it was at the selected commit, so that I can inspect a past state.
70. As a developer, I want to view a file's contents at that commit with syntax highlighting, so that I don't have to check it out.
71. As a developer, I want to find a file by name in the selected commit (Ctrl+Shift+F), so that I can reach it quickly.
72. As a developer, I want to save a file from that commit to disk or open it as a temporary file, so that I can use an old version.
73. As a developer, I want to open history or blame for a file in the tree, so that I can trace it.

### File history and blame

74. As a developer, I want a File History window listing only commits that touched a file, so that I can follow its changes.
75. As a developer, I want file history to follow renames, so that it doesn't stop at a move.
76. As a developer, I want Commit, Diff, View and Blame tabs for the selected revision, so that I can study it from each angle.
77. As a developer, I want blame to show the author, date and commit beside each block of lines, so that I know where each line came from.
78. As a developer, I want hovering over a blamed line to show the commit message, so that I get the reason without navigating.
79. As a developer, I want to jump from a blamed line to its commit in the main grid, so that I can see the full change.
80. As a developer, I want to blame the revision before a line's commit, so that I can look past a trivial change.
81. As a developer, I want blame to be able to ignore whitespace and detect moved lines, so that attribution is meaningful.

### Checkout, branches and tags

82. As a developer, I want right-clicking a commit to offer checkout of each branch pointing at it, so that I can switch to one directly.
83. As a developer, I want checking out a remote branch to offer a local tracking branch, so that I don't accidentally detach HEAD.
84. As a developer, I want to check out a commit detached, with an explanation of what that means, so that I can inspect or build it.
85. As a developer, I want a checkout branch dialog (Ctrl+.), so that I can pick any branch by name.
86. As a developer with uncommitted changes, I want checkout to offer keeping them, stashing them, or discarding them, so that I choose what happens to my work.
87. As a developer, I want to create a branch at the selected commit (Ctrl+B), optionally checking it out, so that I can start work from any point.
88. As a developer, I want to rename (F2) or delete (Delete) a branch, so that I can keep my branches tidy.
89. As a developer, I want a warning before deleting an unmerged branch, so that I don't lose commits.
90. As a developer, I want to create a lightweight or annotated tag at a commit (Ctrl+T) and delete tags, so that I can mark releases.

### Merge, rebase and history actions

91. As a developer, I want to merge a selected branch or commit into the current branch (Ctrl+M), with fast-forward, no-fast-forward and squash choices, so that I can integrate work.
92. As a developer, I want to rebase the current branch onto a selected commit (Ctrl+Shift+E), so that I can keep history linear.
93. As a developer, I want to cherry-pick or revert a commit, so that I can apply or undo one change.
94. As a developer, I want to reset the current branch to a commit using soft, mixed or hard mode, with each mode explained, so that I can move it safely.
95. As a developer, I want a prominent notice when a merge, rebase, cherry-pick or revert is unfinished, with Continue, Skip where valid, and Abort, so that I'm never stuck partway.
96. As a developer, I want conflicted files listed, with actions to open my merge tool, take ours or theirs, or mark as resolved, so that I can finish the operation.
97. As a developer, I want "ours" and "theirs" labelled with the actual branch or commit, so that I don't choose the wrong side during a rebase.

### Committing

98. As a developer, I want a Commit window (Ctrl+Space) with unstaged files, staged files, a diff and a message box, so that I can prepare a commit.
99. As a developer, I want to stage and unstage selected files or all files, so that I can control what is included.
100. As a developer, I want to stage and unstage individual hunks or lines, so that I can split mixed changes.
101. As a developer, I want to discard changes to files, hunks or lines after confirmation, so that I can remove unwanted edits.
102. As a developer, I want untracked files listed and an option to add them to the ignore file, so that new files aren't missed.
103. As a developer, I want to amend the last commit with its message pre-filled, so that I can fix mistakes.
104. As a developer, I want a warning when amending a commit that is already on its remote, so that I don't rewrite shared history unknowingly.
105. As a developer, I want Commit and Commit & Push buttons, so that I can finish in one step.
106. As a developer, I want to reuse a recent message, and to have an unfinished message kept if I close the window, so that I don't retype it.
107. As a developer, I want my repository's hooks, signing settings and commit template honoured, so that commits match those made on the command line.
108. As a developer, I want a failed hook's output shown and my message and staging kept, so that I can fix the problem and retry.
109. As a developer, I want committing with a detached HEAD to be clearly flagged, so that I don't lose the commit later.
110. As a developer, I want to create fixup (Ctrl+X) and squash (Ctrl+Shift+X) commits for a selected commit, so that I can prepare a later cleanup.

### Stash

111. As a developer, I want to stash changes with an optional message and optional untracked files, so that I can set work aside.
112. As a developer, I want to view a stash's changes, so that I can remember what it holds.
113. As a developer, I want to apply, pop or drop a stash, with confirmation before dropping, so that I can restore or discard it.

### Remotes

114. As a developer, I want to fetch one or all remotes, optionally pruning, so that I can see others' work.
115. As a developer, I want a pull dialog (Ctrl+Down) with merge, rebase and fetch-only choices, so that I control how changes are integrated.
116. As a developer, I want a push dialog (Ctrl+Up) in which I choose the remote and branch and can include tags, so that I can publish work.
117. As a developer, I want quick fetch, pull and push shortcuts that use the configured upstream, so that routine syncing is one keystroke.
118. As a developer, I want pushing a new branch to offer to set its upstream, so that later syncs work.
119. As a developer, I want a rejected push explained, with the option to pull first, so that I know what to do next.
120. As a developer, I want force push to use lease protection and require confirmation, so that I don't overwrite someone else's work.
121. As a developer, I want live output and a Cancel button for network operations, so that I can see progress and stop a slow one.
122. As a developer, I want SSH and HTTPS credentials requested through a graphical prompt, so that authentication never hangs invisibly.
123. As a developer, I want to add, edit, rename and remove remotes, so that I can manage where I sync.
124. As a developer, I want to delete a remote branch after a confirmation naming the remote, so that I can clean up merged work.

### Keyboard, safety and settings

125. As a user, I want the default shortcuts below to work in their contexts, so that my habits carry over.
126. As a developer, I want to view and change shortcuts, so that I can resolve clashes with my desktop.
127. As a keyboard user, I want direct focus keys for each panel and full keyboard operation of menus and dialogs, so that I can work without a mouse.
128. As a developer, I want actions that don't apply to be disabled, so that I'm not offered something that will fail.
129. As a developer, I want confirmation before anything that can lose work, stating exactly what will be affected, so that I don't lose it by accident.
130. As a developer, I want to see the Git command and its full output when something fails, so that I can diagnose it.
131. As a developer, I want to open a terminal at the repository (Ctrl+G), so that I can do anything the app doesn't cover.
132. As a Fedora user, I want to install the app as an RPM with a launcher entry and icon, so that it behaves like any other application.

### Worktrees

133. As a developer, I want the left panel to list the repository's worktrees with their folder and branch, so that I can see where each branch is checked out.
134. As a developer, I want to see which worktree I'm in, and which are locked or have lost their folder, so that I know what state they are in.
135. As a developer, I want to open another worktree from the left panel or from the message that a branch is in use there, so that I can switch to it without looking for its folder.
136. As a developer, I want to create a worktree from a branch or commit, so that I can work on something else without disturbing my current files.
137. As a developer, I want to remove a worktree after being warned about anything I would lose, so that I can clean up safely.
138. As a developer, I want to clean up entries of worktrees whose folders are gone, so that their branches can be used again.

### Version, updates and distributions

139. As a user, I want to see the app's version, so that I know what I am running.
140. As a user, I want to be told when a newer version is on GitHub and to install it from the app, so that I stay up to date without effort.
141. As a user, I want to switch that check off, so that the app contacts nobody without my wish.
142. As a user of another distribution, I want a package made for it, so that I can install the app there.

## Implementation Decisions

### Platform

- C++ with Qt 6 Widgets and KDE Frameworks 6, built with CMake and Extra CMake Modules. Target the current Fedora KDE release on Wayland. The desktop UI uses Widgets, not QML.
- Use KDE Frameworks for standard application concerns: actions and shortcut editing, configuration, icons, message banners, translated strings and syntax highlighting.
- The application needs a name and its own icon. Until one is chosen, keep the name in a single place so it is easy to change.

### Git access

- All repository access goes through the installed `git` executable. This honours the user's configuration, hooks, signing, credential helpers, SSH setup and worktrees exactly as the command line does. Do not add libgit2 or another Git implementation.
- Pass arguments as a list, never through a shell. Separate revisions from paths explicitly, so names that look like options are safe.
- Use machine-readable, NUL-delimited output formats wherever Git offers them. Don't parse text meant for people. Run with a fixed locale. Handle paths that aren't valid UTF-8 without corrupting them.
- Run Git asynchronously so the UI thread never waits on it. Selecting something new cancels or discards the results of older requests, so stale results are never shown.
- Background reads must not take optional repository locks. Only one state-changing command runs at a time per repository; conflicting actions are disabled meanwhile.
- Disable terminal prompts. Route credentials through a graphical askpass program, preferring KDE's. The app never stores credentials itself.
- Git commands must never open a terminal editor. The app supplies messages itself.

### Modules

- **Git runner:** starts, streams, cancels and reports the outcome of Git processes.
- **Repository:** the one interface the UI uses for reads (history, refs, status, diffs, trees, blame) and for actions. It hides command lines and parsing from the UI.
- **Graph layout:** turns ordered commits and their parents into lanes and edges, incrementally, with no UI dependency.
- **Shared views:** the revision grid, the file list, the text/diff viewer and the commit details view. The main window, File History window and Commit window reuse these rather than having separate versions.
- **Windows and dialogs:** the main window, File History, Commit, and the action dialogs.
- **Command registry:** each user action is defined once, with its label, icon, shortcut, context and availability. Menus, toolbar and context menus all draw on it.

### Revision grid

- Stream history in topological order, showing the first rows before loading finishes. Paint only visible rows. Do not cap history silently.
- Performance target: on a repository with 100,000 commits, first rows appear within one second and scrolling stays smooth during loading, measured on the developer's machine with a warm disk cache.
- Working directory and Commit index are artificial rows, shown when a working tree exists. Commands needing a real commit are disabled for them.
- When a filter omits intervening commits, the graph must not draw misleading direct parent links.

### Selection and comparison

- One selected commit is compared with its first parent. A root commit is compared with the empty tree.
- With two selected commits, the first selected is the base (A) and the second is the target (B), whatever their order in the grid. The Diff tab names both and offers a swap.
- With more than two selected, the Diff tab asks the user to select one or two. It does not guess.
- With multiple commits selected, the Commit and File tree tabs show the most recently selected one.

### Commit context menu

- Items: checkout branch (one entry for each branch at the commit), checkout detached, merge into current branch, rebase current branch onto this, reset current branch to here, create branch, create tag, rename or delete branch, delete tag, cherry-pick, revert, create fixup or squash commit, compare actions, and copy to clipboard.
- Cherry-picking or reverting a merge commit requires choosing the mainline parent.

### Safety

- Require confirmation for hard reset, discarding changes, dropping a stash, deleting unmerged branches, deleting remote branches and force pushing. State what will be lost, and make Cancel the default.
- Force push always uses lease protection. Plain force is not offered.
- Never automatically stash, discard or force anything. Never automatically delete a lock file; report it instead.
- Unfinished operations are detected from the repository's actual state, so those started on the command line or before a restart are also recognised.

### Partial staging

- Hunk and line staging builds a patch and applies it to the index through Git. It must be correct for files with no trailing newline, CRLF line endings, new files and deleted files. If the file has changed since the diff was shown, refuse and refresh rather than apply a stale patch.

### Keyboard shortcuts

The same key can have different meanings in different contexts, so shortcuts are scoped to the focused panel or window; a focused panel takes priority over the main window. Single-letter shortcuts must never fire while a text field has focus.

| Context | Defaults |
| --- | --- |
| Main window: repository | Ctrl+O open; Ctrl+W close; F5 refresh; Ctrl+, settings; Ctrl+G terminal |
| Main window: focus | Ctrl+0 left panel; Ctrl+1 grid; Ctrl+2 Commit; Ctrl+3 Diff; Ctrl+4 File tree; Ctrl+Tab and Ctrl+Shift+Tab next and previous tab; Ctrl+E filter; Ctrl+Alt+C toggle left panel |
| Main window: actions | Ctrl+Space commit; Ctrl+. checkout; Ctrl+B create branch; Ctrl+T create tag; Ctrl+M merge; Ctrl+Shift+E rebase; Ctrl+Shift+F find file |
| Main window: sync | Ctrl+Down pull/fetch; Ctrl+Up push; Ctrl+Shift+Down quick fetch; Ctrl+Shift+P quick pull; Ctrl+Shift+Up quick push; F8 quick pull or fetch; Ctrl+Alt+Up stash; Ctrl+Alt+Down stash pop |
| Grid: navigation | Ctrl+P parent; Ctrl+N child; Ctrl+Left and Ctrl+Right first and last parent; Alt+Left and Alt+Right back and forward; Alt+Down and Alt+Up next and previous quick-search match; Ctrl+Shift+G go to commit; Ctrl+Shift+C current commit; Ctrl+\ toggle between artificial rows and HEAD |
| Grid: compare and act | Ctrl+D compare to working directory; Ctrl+L select as base; Ctrl+R compare to base; F2 rename ref; Delete delete ref; Ctrl+X fixup; Ctrl+Shift+X squash |
| Grid: filter and view | Ctrl+I filter; Ctrl+Shift+I clear filter; Ctrl+Shift+H clear path filter; Ctrl+Shift+A all branches; Ctrl+Shift+U current branch only; Ctrl+Shift+T filtered branches; Ctrl+Shift+R toggle remote branches; Ctrl+Alt+T toggle tags |
| File lists | F3 difftool; F4 edit; Ctrl+F3 open as temporary file; H history; B blame; T show in file tree; F filter grid by file; S stage; U unstage; R reset |
| Text and diff viewer | Ctrl+F find; F3 find next, or difftool when there is no search; Shift+F3 find previous; Ctrl+G go to line; Alt+Down and Alt+Up next and previous change; Ctrl++ and Ctrl+- more and less context; Ctrl+E entire file; X syntax highlighting; Ctrl+D word highlighting; Ctrl+Shift+W ignore whitespace; S, U, R stage, unstage, reset lines; Shift+S, Shift+U, Shift+R the same for hunks |
| Commit window | Ctrl+1 unstaged; Ctrl+2 diff; Ctrl+3 staged; Ctrl+4 message; Ctrl+S stage all; Ctrl+N and Ctrl+P next and previous file; F3 difftool; F5 refresh |
| Left panel | F2 rename; Delete delete; F3 search |

- F5 refreshes the main window as well as the Commit window.
- Use the defaults even where Plasma might intercept one globally. Users can reassign them in the shortcut editor.

### State

- User preferences, recent repositories, window layout and shortcuts are stored in the user's KDE configuration. Unfinished commit messages are kept per repository. The app adds no files of its own to a working tree.

## Testing Decisions

- **One seam: the main window.** Tests launch the real main window using Qt's offscreen platform, open temporary repositories created with the real `git` executable, and act as a user would, through keys, clicks, menus and dialogs. The File History and Commit windows are opened from the main window and are part of the same seam.
- A good test asserts only what a user could observe: what is displayed and enabled, and the resulting repository state as reported by `git`. Tests don't call the Repository, Git runner or graph modules directly, assert on command lines, or mock Git.
- Use Qt Test run through CTest. Find controls by stable object or accessible names, not position. Wait for observable conditions, never fixed delays.
- Isolate each test from the developer's machine: a temporary home and configuration, fixed identity, dates, locale and default branch name, no signing, and no external network.
- Use local bare repositories as remotes. This covers fetch, pull, push, rejected pushes and failed leases. Use stub executables, set through normal Git configuration or environment, for askpass, difftool and mergetool.
- Repository fixtures: empty, linear, branched and merged, octopus merge, multiple roots, renamed files, detached HEAD, linked worktree, dirty tree, unfinished merge and rebase, stashes, binary files, unusual path names, and CRLF or missing final newline.
- Prioritise tests for:
  - Two-commit comparison, including direction and swap.
  - Commit menu contents and availability for each kind of row.
  - Checkout with uncommitted changes.
  - Cancelling every destructive action leaves the repository unchanged.
  - Hunk and line staging edge cases.
  - Conflict, continue and abort flows.
  - Failed hooks and rejected pushes.
  - Shortcut scoping, including keys whose meaning depends on the focused panel.
  - Rapid selection changes never show stale details.
- Graph correctness is checked through each row's accessible description, which states its lane and parent connections. This also helps screen-reader users. Avoid pixel-comparison tests.
- Check the 100,000-commit performance target with a separate opt-in benchmark, not the normal test run. Check appearance, dark theme and Wayland behaviour by hand.
- There is no prior art in this repo: it contains no code yet. The first implementation issue should establish this harness with one end-to-end test that opens a repository and sees its commits.

## Out of Scope

- Console and Build Report tabs, and any build-server integration.
- The GPG tab. Existing Git signing settings still apply when committing.
- Cloning and initialising repositories; the app opens existing ones.
- Interactive rebase, including editing, reordering or automatically squashing commits.
- A built-in merge editor or side-by-side diff editor; external tools handle these.
- Submodule management beyond showing that a submodule changed.
- Moving, locking and repairing worktrees.
- Bisect, reflog browsing, Git notes, patches and archives.
- GitHub or other hosting integration, including pull requests. The app looks there only for its own updates.
- Plugins, custom scripts and avatars downloaded from the internet.
- Platforms other than Linux on 64-bit PCs, and formats that work on any distribution, such as Flatpak and AppImage.

## Further Notes

- The brief describes browsing, comparison, checkout, merge, history and blame. Commit, stash and remote sync were added to scope by the project owner while this spec was being prepared.
- This spec is too large for one implementation issue. Suggested order: test harness and opening a repository; revision grid and refs; Commit, Diff and File tree tabs; comparison; history and blame; branch actions; conflicts; commit window; stash; remotes; packaging. Each step should leave a usable app.
- The reference screenshots are from around version 3. They guide layout, not exact appearance.
- There is no glossary or ADR yet. Good first glossary terms are revision grid, left panel, artificial row, base and target. The stack and the use of the `git` executable are good candidates for ADRs.
