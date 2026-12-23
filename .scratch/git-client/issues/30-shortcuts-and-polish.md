# 30: Shortcut editor, keyboard audit and theme pass

Status: resolved
Blocked by: 02, 09, 10, 11, 13, 15, 17, 21, 22, 24, 25, 26, 29, 34, 35, 36
Spec: ../spec.md (user stories 18, 125, 126, 127)

## What to build

All the Git Extensions keys in the spec work where I expect, I can change any of them, and the finished app looks at home in KDE.

## Acceptance criteria

- [x] Every shortcut in the spec's table works in its context; tests cover keys whose meaning depends on the focused panel
- [x] All actions are listed in a shortcut editor (reachable from Ctrl+, settings), clashes in the same context are reported, and changes persist
- [x] Every menu and dialog can be operated by keyboard with a sensible focus order and initial focus
- [x] The grid, graph, ref labels, diffs and blame are readable in Breeze Light and Breeze Dark, and follow the system font and scaling
- [x] A manual checklist for appearance and Wayland behaviour is run and its results recorded in this ticket's comments
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

### Decisions

- Tools > Settings holds only the shortcut editor for now. It lists the commands of every window, also those without a default key. Two keys can be set for each command, each a single key press: keys in a row can't mean one thing in a panel and another in its window.
- A clash is the same key in the same window or the same panel. A key that a panel has and its window too is no clash, because the panel's wins. The dialog can't be accepted while there is a clash. Recent repositories aren't listed.
- S, U and R stage, unstage and discard in the Commit window and, for the Working directory and Commit index rows, in the main window's Diff tab, as the spec's table of keys says. A key changed in Settings changes in both. (Corrected after the final review: they used to work in the Commit window only.)
- The editor uses a part of KXmlGui that needs KDE Frameworks 6.12, so the build and the package now ask for that.
- Window sizes, panels and columns now start in proportion to the font. Sizes that the user has set are still remembered.
- Syntax colours are moved towards the text colour where they would be hard to read on an added or removed line.

### Checklist: checked

By pictures made without a display, with KDE's platform theme and the Breeze style, each looked at: Breeze Light and Breeze Dark, at the usual size, with a 16 point font, and at scales of 1.5 and 2 (eight variants). They show the main window with each tab, find, a comparison, an unfinished merge and an error; the Commit, Resolve Conflicts and File History windows with blame; the commit menu; and 22 dialogs, including pull, push, rebase, the worktree dialogs and the list confirmation.

- [x] Text, graph, labels, diffs and blame are readable. Fixed: dim symbols and comments on changed lines, and line numbers slightly lower than their lines.
- [x] Nothing overlaps or is cut off. Fixed: overlapping text in the Reset dialog and cut off text in others with a large font or a small screen, a very narrow Message column, and cut off keys in the shortcut editor.
- [x] Every key of the spec's table works in its context, from every panel (tests).
- [x] Dialogs: initial focus, Tab order, unique letters, Escape (tests of 26 dialogs). Unique letters in all of the main window's menus, and context menus from the keyboard (tests).

Seen but left alone: on a selected row without the focus, Breeze Light draws some icons white on pale blue. The icons come from the theme.

Not in the pictures: the progress dialog during a transfer, adding or editing a remote, the branch filter and the question before a detached checkout. All four, and the failure dialog, are in the keyboard and large font tests. (The progress and failure dialogs were added to them after the final review.)

### Checklist: checked by a person

Run the installed app in a Plasma Wayland session. On 2026-12-23 the user reported that all is good, for the list as a whole, without notes on single items:

- [x] Launcher: find Offshoot in the application menu. Its icon shows there, in the task bar and in the window's title bar.
- [x] Windows: open the Commit and File History windows, close the app and start it again. Sizes are kept, and dialogs open over their window.
- [x] Scaling: set 150% in System Settings > Display, and drag the window between screens with different scales. Text and graph stay sharp.
- [x] Theme and fonts: switch between Breeze Light and Dark, then change the general and fixed width fonts, while the app is open with a diff showing. Everything follows, including the diff.
- [x] Keys that Plasma may take first: try Ctrl+Space in the main window, which opens the Commit window, Ctrl+Tab and the Menu key.
- [x] Shortcut editor: in Settings, click a shortcut and press a new key. It is recorded, works after OK, and still works after a restart.
- [x] SSH: fetch from a remote whose key has a passphrase that isn't in the agent. A prompt appears, and cancelling it ends the fetch.
- [x] HTTPS: fetch from a private remote without stored credentials. A prompt appears, and the password is shown nowhere.
- [x] Clipboard: copy a commit hash, close the app and paste.
