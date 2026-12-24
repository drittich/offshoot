# Development guide

## Module map

| Folder | Holds | May use |
| --- | --- | --- |
| `src/git/` | `GitRunner` runs git processes. `Request` is the handle to a running read. | Qt, KF6 I18n for messages |
| `src/repository/` | `Repository`, the UI's only way to Git, and plain structs such as `Commit`. Command lines and parsing stay here, and `pathText`. | `git/` |
| `src/graph/` | `GraphLayout` arranges commits into the lanes and lines of the commit graph. | Qt Core only |
| `src/views/` | Widgets that several windows share, such as `RevisionGrid`. They know nothing of the windows. | `repository/`, `graph/`, and `Request` and `GitError` from `git/` |
| `src/windows/` | `MainWindow`: holds the open repository, HEAD, title, message banner and panels. `ActionRunner` runs changes; the dialogs are here too. | everything |
| `src/features/` | One file per feature: registers its commands, opens its dialogs, connects its panels. | everything |
| `src/app/` | Startup, `CommandRegistry`, `Updater`, `RecentRepositories`, `MessageDrafts` and `ShortcutSettings` (stored settings), `windowcommands.cpp` (the commands of the other windows) and the generated `appinfo.h`. | |

`src/**` and `tests/test_*.cpp` are globbed, so a new file needs no CMake edit. The application's name is set at the top of the root `CMakeLists.txt`; in C++ use `AppInfo`, never a literal.

## Add a command

1. Create `src/features/<feature>.cpp` with a function like `addRepositoryCommands(MainWindow *)`.
2. Declare it in `features.h` and call it in `features.cpp`.
3. In it, call `window->commands()->add({...})`. `repositorycommands.cpp` is the example.

- `id` is `<area>.<verb>`. It is the key for stored shortcuts, so don't change it later.
- `menu`, `section` and `inToolBar` place the command. For a context menu, use `menu->addAction(commands->action(id))`. For a submenu, call `setMenu` on the action that `add` returns, as `addRecentMenu` does.
- `isAvailable` disables the command when it doesn't apply. It is evaluated again after a repository opens and after each refresh. If it depends on anything else, such as the selection, call `updateAvailability()` when that changes.
- To place a command in a second menu, call `commands->addToMenu(id, menu, section)`.
- `MenuId::ChangedFile` is the context menu of the Diff tab's file list, and `MenuId::TreeFile` that of the File tree tab. See "File tree".
- `MenuId::Ref` is the context menu of the left panel's refs, and `MenuId::Worktree` that of its worktrees. `MenuId::Commit` is the context menu of the grid's commits, and `MenuId::CopyCommit` its Copy to Clipboard submenu. For entries that depend on the commit, connect to `aboutToShow` of `commands->menu(MenuId::Commit)`, as `features/checkout.cpp` does.

### Shortcuts

A command's shortcuts apply to the whole window, unless you set `panel` to a widget. Then they work only while the focus is in that widget:

```cpp
commands->add({.id = u"viewer.toggleSyntax"_s, .text = …, .shortcuts = {Qt::Key_X}, .panel = viewer, .run = …});
```

- A panel's key wins over the same key on the window, and an inner panel's over an outer one's.
- A disabled panel command still owns its key: nothing happens, rather than the window's command running. If a key does two things in one panel, register one command that decides.
- Text fields come first. While one is being edited, letters are typed and keys such as Delete edit, even if a panel uses them. Other panel keys, such as F3, work from its text fields. Read-only text isn't a text field.
- Don't add a `QShortcut`, or a `QAction` with its own shortcut, for a key that the window uses too: Qt treats it as ambiguous and runs neither.
- The priority applies to single key presses. Shortcuts of several keys in a row work in a panel, but must not clash with the window's.

The user can change every shortcut in Tools > Settings (Ctrl+,), also those of commands that have none by default. `.shortcuts` is only the default, so don't write a key in a message or label: read it from the action.

- The editor lists the main window's commands from its registry. The other windows aren't open then, so their commands are listed in `app/windowcommands.cpp`, with text, default shortcuts and scope. Add yours there, and leave `text` and `shortcuts` out of `add`. A command that the main window has too, such as those of `FileTools` and `StagingCommands`, is registered with both in every window; add its other scopes to `otherScopes`.
- Set `description` if the text is clear only in its menu, such as "Commit Hash" under Copy to Clipboard.
- Two commands clash if they have a key in common in the same scope, which is a whole window or one panel. `ShortcutEditor` reports that, and the dialog can't be accepted until it is resolved.
- `tests/test_defaultshortcuts.cpp` presses every key of the spec's table in every panel.

## Add a repository read

1. Declare a method on `Repository` that takes a `Callback<T>` and returns a `Request`. Implement it in its own file, as `history.cpp` does.
2. Run git with `m_git.run(request, arguments, finished, output)`. Pass `output` only to parse while git is still running.
3. Return `std::unexpected(result.error)` on failure, so the UI can show the command and its output.

- Use plumbing or `-z` formats, and options that override the user's configuration. Put `--` before paths.
- Don't parse text meant for people, except where Git says something in no other way. `GitRunner` fixes the locale, so the text is always English, and a text that isn't recognised must leave the user no worse off than if the app hadn't looked. The exceptions:
  - `drop` in `stash.cpp` reads which commit `git stash drop` dropped. Git drops by number only, and a look before or after wouldn't tell what another program did at the same moment.
  - `reportsMarker` in `conflict.cpp` recognises "leftover conflict marker" in the output of `git diff --check`, which has no format for programs. Searching the files for markers would ignore the length that the user's attributes set for them.
  - `findLockFile` in `gitrunner.cpp` finds the lock file that an error message blames. Git reports it only there.
  - `rejectionOf` in `push.cpp` reads why a ref was rejected. `git push --porcelain` has the reason only as text in its last field.
- Arguments are `QByteArray`. Keep file paths as the bytes git printed; converting them to `QString` and back can corrupt them.
- Capture `m_git` by value and the request as a `std::weak_ptr`, never `this`. A read may outlive the `Repository`.
- For several commands in a row, call `run` again from `finished` with the same request (see `loadHead`).
- To use a read inside a change, wrap it in `readWithinChange`, which keeps it from being stopped (see `discard`).

The caller keeps the `Request` in a member. Starting the next read by assigning over it cancels the old one, and none of the old callbacks run. Don't add your own staleness checks.

Use this only for reads: dropping the `Request` stops git. Anything that changes the repository goes through the next section.

## Add an action that changes the repository

`src/features/branchesandtags.cpp` and `src/repository/refchanges.cpp` are the examples.

1. Declare a method on `Repository` that takes a `Callback<void>` and returns nothing. For one command, implement it with `change(arguments, done)`. For several, call `m_git.runChange` again from its callback, as `deleteRef` does, and stop at the first failure.
2. Register the command with `.changesRepository = true`. It is then disabled while another change is being prepared or is running. `isAvailable` says only whether it applies.
3. Run it, saying what failed if it does:

```cpp
window->actions()->run(i18n("The tag “%1” could not be created.", name), [=](const Repository &repository, const auto &done) {
    repository.createTag(name, commit, message, done);
});
```

`ActionRunner` does the rest: it runs one change at a time, refreshes the window afterwards whether it succeeded or not, and shows a failure with the command, everything git and its hooks printed, and any lock file in the way. Don't refresh or report failures yourself, and never delete a lock file.

- A change always runs to its end, unless it uses the network (see below). Closing the window waits for it, and closing or switching the repository leaves it running.
- Git can't open an editor, so pass every message as an argument. Check user settings that would ask for one, such as `tag.gpgSign`.
- Give Git a ref's `fullName` where it accepts one. `git branch` doesn't: it needs the bytes after `refs/heads/`.
- `refNameProblem` explains why a new branch or tag can't have a name. `RefNameDialog` is a dialog built on it.
- Open dialogs with `openActionDialog(window, dialog)`, which closes them if another repository is opened. Set the initial focus yourself. It also makes Tab stop at the chosen radio button of a group, and keeps the dialog high enough for its wrapped text.
- Add each new dialog to the table in `tests/test_dialogkeys.cpp`. It checks the initial focus, that Tab reaches everything in order, that letters after "&" are unique, that Escape closes it, and that a large font fits. Letters must be unique within each menu too.

If a change can succeed in several ways, use `runWithResult` and report the result with `window->showSuccess(message)`, as `features/merge.cpp` does. Treat conflicts as a result, not a failure: the notice below explains them.

If another change follows at once, as the push does after a commit, call `expectNext` while the first one runs. A window that the user closes meanwhile then waits for both, and stays open if the second one needs the user.

### Use the network

`features/remotes.cpp` and `Repository::fetch` are the examples.

1. The `Repository` method also takes a `std::shared_ptr<Transfer>`. Run git with `m_git.runTransfer(transfer, arguments, finished)`, and pass `--progress`, because Git doesn't see a terminal.
2. Start it with `window->actions()->runNetwork(title, failure, change)`. It works like `run`, and also shows the live output with a Cancel button.

- Cancelling sends SIGTERM to git and everything it started, including ssh and an open password prompt. Git then removes its own lock files. If git hasn't ended after five seconds, all of them are killed, which can leave a lock file.
- **Use `runTransfer` only for commands that can stop at any point.** `git pull` isn't one, because it also changes the working tree. Run `git fetch` with `runTransfer`, then merge or rebase with `runChange`.
- With several commands in a row, `runTransfer` won't start another after Cancel, but `runChange` will. Check `transfer->isCancelled()` before that.
- A cancelled change isn't reported as a failure, and `ActionRunner::finished` says that it was cancelled. A push may have reached the remote before it was cancelled.
- Every git command asks for passwords through `SSH_ASKPASS`, `ksshaskpass` or another `ssh-askpass`, in that order. A cancelled prompt makes git fail.
- For an error that the app found itself, use `GitError::because(text)`.
- `GitError` and the live output never contain credentials. `GitResult::output` can, so don't show it. Show a remote's address with `shownAddress`.

### Pull

- `features/pull.cpp` fetches with `Repository::fetchForPull`, then calls `merge` (`features/merge.h`) or `rebaseOntoFetched` (`features/rebase.h`) as a second change. If the first of two changes uses the network, start it with `runNetworkWithResult`. Its `then` isn't called after a failure, a cancel or a switch to another repository, but check `window->isVisible()`, because the user may have closed the window.
- `fetchForPull` reads the fetched commit from `FETCH_HEAD`, as `git pull` does. The remote-tracking branch may be missing, or be left over from a branch deleted on the remote.
- `Remotes::upstreamOf(branch)` gives a branch's upstream on a remote, and `localUpstreamOf` the local branch that it follows instead. `configuredWay` in `features/pull.cpp` reads `pull.rebase`, `pull.ff` and `merge.ff` in Git's order. `withRemotes` and `fetch` are in `features/remotes.h`.
- `RemoteBranchFields` is the part of a dialog that asks for a remote and one of its branches. For a push, call `suggestFor`, which also suggests a branch that the remote doesn't have yet.

### Push

- `features/push.cpp` runs `Repository::push` and `deleteRemoteBranch`, and `PushDialog` asks what to push. `quickPush` in `features/push.h` pushes to the upstream, or opens the dialog if that isn't possible or clearly meant. It reads the remotes and refs again, because the left panel may not show the last commit yet.
- Start every push command with `pushCommand`, and give full names on both sides of a refspec. The user's configuration could otherwise push more: tags, submodules or a whole mirror.
- To overwrite or delete a remote branch, pass the commit that the confirmation was about. Never use `--force`, a `+` refspec or a lease without a commit: any fetch would weaken that.
- A rejection is part of the `PushReport`. `failIfRejected` turns it into a failure for `ActionRunner`, so that closing the window doesn't hide it.
- To explain a failure or add a button that offers a remedy, give `runNetwork` or `runNetworkWithResult` a function that returns a `FailureAdvice`.
- If a push is cancelled, never say that the remote is unchanged. `warnIfCancelled` tells the user.
- `pullBranch` in `features/pull.h` pulls a certain remote branch into the current one.

### Add a confirmation

Ask with `confirmAction(window, {...}, confirmed)`, or in a second window `confirmAction(mainWindow(), {...}, confirmed, this)`, before anything that can lose work. Cancel is the default. Give the exact `consequences`, and list what will be lost in `items`.

If you have to read something first, use `prepare`. It keeps other changes disabled meanwhile:

```cpp
window->actions()->prepare<QList<Commit>>(failure, read, [=](const QList<Commit> &lost) {
    confirmAction(window, {.question = …, .consequences = …, .items = …, .button = …}, [=] {
        window->actions()->run(failure, change);
    });
});
```

The repository may change while the user is thinking. Where that could lose something the confirmation didn't mention, check again as part of the change, as `deleteRef` does. For uncommitted files, pass `ConfirmedFiles` with their stamps, and use `unconfirmedFilesError`: a listed file can have been edited again. A change that moves the current branch has to go where the user saw it: pass the `Head` that was shown, and use `unlessHeadChanged`.

The dialog shows every item in a list that scrolls, so don't shorten the list or a name in it. For things of several kinds, give `lists` with a heading each instead of `items`.

For a dialog of options that each need explaining, use `createText`, `addOption` and `addItemList` from `windows/dialogoptions.h`. `createButtons` there makes the OK and Cancel buttons of any dialog.

If the user confirms the loss of certain files, pass that list to the change. Read the files at risk again there, and stop if `unconfirmedFilesError` finds one that wasn't listed. `Repository::reset` is an example.

### Check something out

Call `checkOut(window, target, name, failure)` from `windows/checkout.h`, never the `Repository` methods behind it. It asks the user whether to keep, stash or discard uncommitted changes, and warns before leaving commits that are on no branch or tag.

- It never overwrites untracked or ignored files. The checkout fails instead, and nothing changes.
- It refuses while a merge, rebase, cherry-pick or revert is unfinished, because stashing would cancel a merge.
- A failed `git switch` may still have switched, if the `post-checkout` hook is what failed.

## Window layout

- Give sizes in characters and lines, with `resizeToText`, `textWidth` and `textHeight` from `windows/windowsizes.h`, so that they follow the font.
- Use `useFixedFont` for output and code. It follows a change of the system's font.
- `TextColors` moves syntax colours towards the text colour where they would be hard to read on an added or removed line.

`MainWindow` has `RefsTree` on the left (object name `leftPanel`), the revision grid at the top right and the `detailTabs()` below it. Sizes and the left panel's visibility are saved in the `Layout` settings group.

- To add a tab, call `window->detailTabs()->addTab(...)` from your feature function. Its focus command calls `window->showDetailTab(widget)`; `layoutcommands.cpp` has the others.
- To follow the selection, connect to `RevisionGrid::selectedCommitChanged` and read `selectedCommit()`, or `selectedRevision()` if uncommitted work matters too, as `commitdetails.cpp` does. It is also emitted after a refresh, so there is no need to connect to `refreshed` as well. With several rows selected, it is the latest one. If all of them matter, connect to `selectionChanged` and read `selectedRevisions()`, which has them in the order they were selected.
- After loading, the grid selects the commits selected before, in the same order, or else HEAD. A refresh keeps the old rows until the new ones reach the place the user is at, so rows don't jump. Scrolled to the top, the grid stays there and shows new commits.

## Add a window

`CommitWindow`, opened by `features/commit.cpp`, is the example. Derive from `SecondaryWindow` and pass it the main window. That gives it:

- **`commands()`**, a `CommandRegistry` of its own. Shortcuts for the whole window work only while that window is active, and panel shortcuts work as in the main window. Commands with `changesRepository` are disabled in every window while a change runs. Prefix ids with the window, as in `commitWindow.commit`. There is no menu bar unless a command names a menu; `action(id)` gives a button or your own `QMenu` its entry.
- **`viewerCommands()`**, for the window's file viewers.
- **`repository()`**, which never changes. The window closes when another repository is opened or this one is closed.
- **`showMessage` and `showError`**, the banner above the contents. Pass the contents to `setContents`.
- **Ctrl+W**, which closes it.

Then:

- Show it with `present()`. If there should be only one, keep it in a `QPointer` and check `isHidden()` too, because a closed window is deleted a moment later.
- Read on `MainWindow::refreshed`, and refresh with `mainWindow()->refresh()`, so that all windows agree.
- Run changes with `mainWindow()->actions()->run(failure, change, this)`. The last argument puts the failure dialog over your window. To react to success, wrap `done` as `CommitWindow::commit` does, holding the window in a `QPointer`.
- To delay closing, override `queryClose()`. The main window closes the others first, and stays open if one refuses. Never refuse once `mainWindow()->repository()` is another one.
- The window isn't a child of the main window, because the desktop would then keep it in front. `MainWindow` still deletes it, and closing it doesn't end the program.
- Disconnect from `qApp` signals in the destructor if their slots use the window's widgets.

### The Commit window

- `showStatus` fills both lists. `commitProblem()` says why nothing can be committed, and the Commit button is enabled when it is empty: add further conditions there.
- `MessageEditor` is the message box. `message()` is the text as it will be committed, without the comment lines that came from Git or the template.
- It keeps an unfinished message for each purpose: an ordinary commit, amending a certain commit, or a certain message prepared by Git, such as for a merge. When the purpose changes, the text changes with it and nothing is lost. `MessageDrafts` stores them in the application's configuration by working tree.
- `loadMessage` finds out the purpose on every refresh. To fill in a message for an operation, let Git prepare it (`MERGE_MSG` or `SQUASH_MSG`); `Repository::loadStartingMessage` finds it.
- `runCommit` creates the commit, and then calls `quickPush` for Commit & Push. `commit` asks first if that would amend a commit that is on a remote. When a commit succeeds, remove its draft even if the window is gone, as `runCommit` does.
- `m_shownList` is the list whose file the diff shows. Both lists keep a selection of their own.
- `Repository::stage` and `unstage` take exact paths on standard input. `GitRunner::runChange` accepts any input, such as a patch.
- `Repository::changeLines` stages, unstages or discards lines of a diff. It reads the diff again with the entire file, refuses if that doesn't agree with the diff shown, and builds a patch from it (`partialpatch.cpp`). Because the patch holds the whole file, Git can't apply it anywhere else or to another version.
- `StagingCommands` has the commands `staging.*`, which stage, unstage and discard files, lines and hunks, for this window and for the main window's Diff tab. The Diff tab has one list for both kinds of changes, so the commands look at the comparison it shows.
- `Repository::discard` takes whole files. It refuses if one has changed since `StagingCommands::noteShownFiles` was called, which is before the diffs are read, and never deletes anything that is in the way of a file.

### The File History window

- `Repository::loadFileHistory` takes a `FileRevision` and gives the commits that changed the file, with its path in each of them. A `git log` with one path isn't enough, because it misses renames.
- If the revision is in the history of HEAD, later changes are included. Otherwise the history ends at the revision.
- `RevisionGrid::showCommits` shows a given list of commits instead of reading the history.
- To add a tab, use `m_tabs` in `createContents()`, and update it in `showSelectedCommit()` and when the tab changes, as `showFile()` does. `pathInSelectedCommit()` is the file's path there; never use the path that the window was opened with.
- The Blame tab shows the selected commit, or the working directory if the user was looking at an uncommitted change or chose it with the button. `FileHistory::pathAtHead` gives the path there.
- `selectedFile` in `features/filehistory.cpp` gives the file selected in the Diff or File tree tab, with a commit that has it in its history. For a deleted file, that commit doesn't have the file itself.

### Blame

- `BlameView` shows a file with a note beside each block of lines, and follows a line to earlier versions of the file. `addBlameCommands` gives it its keys, tool bar and menu entries, for any `SecondaryWindow`.
- `Repository::loadBlame` gives each line an `Origin`: the commit, the path there, and the file before that commit. `previous` is empty exactly when there is no earlier version. Don't work it out from the commit's parents, because a rename or merge makes that wrong.
- `loadPreviousLine` takes the line's number in its origin, not the one displayed.
- Call `BlameView::stop()` when the view is hidden, because Git can take long. What was read already stays.
- `TextView::setNotes` shows texts and tool tips beside lines, and works in any text view until its text changes.
- To make blame wait in a test, use `SlowBlame` in `tests/test_blame.cpp`.

## Add a panel

1. Write a widget in `src/views/`. Give each control a user would look for an `objectName`, and an accessible name where it has no visible label.
2. Create it from your feature function, or in `MainWindow` if it is part of the fixed layout.
3. On `MainWindow::repositoryChanged`, clear it and cancel its requests. `repository()` is null if the repository was closed. On `MainWindow::refreshed`, reload from `repository()` and `head()`.
4. Report failures with `MainWindow::showError(message, error)`. A third argument adds a button that offers a remedy.

## Branches, tags and stashes

- Use `shortRefName` for a name without `refs/heads/` or the like, `shortCommitId` for an id whose short form Git hasn't given, and `menuText` from `app/menutext.h` for a name in a menu or on a button.
- `Repository::loadRefs` reads them all into `Refs`. Give Git a ref's `fullName`, not its `name`, which can be ambiguous.
- `RefsTree` reloads on every refresh and emits `loaded(refs)` for anything else that needs them. `RevisionModel::RefsRole` gives the refs on one commit.
- `RevisionGrid::selectCommit(id)` selects a commit, waiting for it if the history is still loading.
- `Repository::loadRemotes` reads the remotes' addresses, and `Remotes::defaultFor(branch)` gives the one to use for a branch.
- A stash's `stash@{n}` changes when another is added or dropped; its `commit` doesn't. Never give Git a number that was read earlier: `applyStash`, `popStash` and `dropStash` find the stash by its commit first.
- To stash as part of a larger change, use `pushStash` from `repository/stash.h`. It says whether there was anything to stash. Check first that no merge or similar is unfinished, because stashing cancels it.
- `git stash apply --index` unstages whatever is staged when it fails, so it is used only while nothing is staged.
- `ShownStash` says whether the Diff tab shows a stash instead of the selected commit. The grid then has the commit the stash was made on selected, and commands about commits use that one.

## Worktrees

- `Repository::loadWorktrees` lists all worktrees, the main one first, and `loadWorktreeOf(branch)` finds the other one that has a branch checked out. Don't parse `git worktree list` elsewhere.
- `Worktree::path` holds bytes. Show it with `pathText`, and pass the bytes to Git.
- `isMissing` means that the folder is gone, also for a locked worktree, about which Git says nothing. `isPrunable` means that Git would remove the entry, although the folder may still exist.
- If the Git directory is elsewhere, as in a submodule, Git gives that as the main worktree's path. `loadWorktrees` corrects this only while the main one is open.
- `RefsTree` lists them. `selectedWorktree()` gives the selected one. `selectedRef()` is empty for a worktree, so commands about refs are disabled there.
- Open one with `MainWindow::openWorktree`, not `openRepository`. It explains a folder that is missing, disconnected or can't be named in a `QString`, and never opens a repository around it instead.
- `features/createworktree.cpp` creates them. To offer it somewhere else, fill in a `WorktreeSource` there. `CreateWorktreeDialog` explains every problem it can find beforehand.
- `git worktree add` creates a new branch first, and keeps it if the rest fails. It also fails if only the `post-checkout` hook did. `Repository::createWorktree` adds to the error what was created nevertheless.
- `MenuId::Worktree` is also the menu of the section's heading. `selectedWorktree()` is empty there, so check it in `isAvailable`.
- The history starts at the HEADs of other worktrees too, unless it is limited to certain branches.
- `features/worktreeremoval.cpp` removes them. `loadWorktreeRemoval` finds everything that would be lost, and `removeWorktree` reads it all again and refuses if anything differs. Anything new that could be lost belongs in `WorktreeRemoval`.
- Git deletes ignored files, and other worktrees and repositories inside the folder, without having to be forced. It wants to be forced if there are submodules, even if nothing is lost.
- Never run `git worktree prune`: it can't be told which entries to remove, and also takes broken ones. `removeMissingWorktrees` removes exactly the entries it is given and can't delete a folder.

## Move around the grid

- To go to a commit, call `RevisionGrid::selectCommit(id)`. If the grid can't show it, the user is told: by the filter's notice, or by `commitNotFound`, which `gridnavigation.cpp` turns into a message.
- `Repository::findCommit` turns a SHA or ref name that the user typed into a commit.
- Every row that is selected is added to the Back and Forward history, whatever selected it. This includes uncommitted work.
- `QuickSearch` takes the letters typed in the grid. A single-letter shortcut with `.panel = grid` would win over it, so don't add one.

## Uncommitted work

- With a working tree, the grid's first two rows are the working directory and the commit index. A `Revision` says which kind of state a row is, so there are no special ids.
- `selectedRevision()` covers every row. `selectedCommit()` is empty on these two, so a command whose `isAvailable` checks it is disabled there without more work. Never assume that a selected row has a commit.
- `Repository::loadStatus` reads the staged and unstaged files, including conflicted and untracked ones. Read it when you need it: the counts in the grid are only as new as the last refresh.
- The model's row numbers include these rows. `RevisionModel::uncommittedRowCount()` is the first commit's row, and `revisionAt(row)` works for every row.
- `changeCounts(files)` gives text such as "2 modified, 1 untracked".

## Unfinished operations

- `window->operationNotice()->operation()` says whether a merge, rebase, cherry-pick, revert or `git am` is unfinished, or files are in conflict. It is read from the repository's actual state on every refresh, so it doesn't matter who started it.
- To make the app finish another kind, include it in `Operation::canBeFinished`, and handle it in `Repository::continueOperation` and `abortOperation`. The notice then shows its Continue and Abort buttons. Add its texts to `features/unfinishedoperation.cpp` and `views/operationnotice.cpp`.
- The notice shows Skip if `Operation::canBeSkipped`, which `identify` sets. `operation.skip` dispatches on the kind.
- To add a button to the notice, add its action where `unfinishedoperation.cpp` handles `operationChanged`.
- If going on or aborting discards work that the user confirmed, wrap it in `unlessOperationChanged`. It fails if the operation is at another point by then.
- A command that Git refuses meanwhile should check for `Operation::Kind::None` in its `isAvailable`, as Merge does. Inside a change, use `unlessOperationUnfinished`. Both recognise operations with `identify` in `operation.cpp`.

### Cherry-pick and revert

- `Repository::applyCommit`, `continueOperation` and `skipCommit` report an `ApplyResult`. They run Git through `ApplyStep`, which skips commits that would change nothing, because Git would stop at each of them. The user is told instead.
- A revert of one commit that stops without conflicts isn't unfinished to Git, so there is no Skip or Abort. `ApplyStep::start` undoes what it left behind.
- `Operation::abortEffect` says what aborting does to a series started on the command line: it can remove commits, or keep everything if the user has committed since.
- After a context menu was used in a test, Qt's offscreen platform still sends keys to it. Trigger `menuItem(...)` instead of pressing keys.

### Rebase

- `Repository::rebase`, `continueRebase` and `skipRebasedCommit` report a `RebaseOutcome`. It is finished, or Git stopped again and the notice explains why.
- Git silently drops a commit when nothing is left of its changes. `leftOut` finds those and the skipped ones by comparing the commits before and after. `features/rebase.cpp` lists them for the user.
- `Repository::rebase` overrides the user's settings for automatic stashing, keeping merges and moving other branches, so that the preview holds.

### Conflicts

- An action that stops on conflicts needs nothing more: after the refresh, the notice offers `ConflictWindow` for any `Operation` with `conflicts`. The window shows what the notice read last and closes when nothing is unfinished.
- `ConflictSide::Ours` and `Theirs` are Git's terms, which mean the opposite of what a user expects during a rebase. Never show them: `conflictSides(operation, head)` gives each side's name and role. For a new kind of operation, extend that and set the commits in `identify`.
- Git doesn't record which stash or squash merge conflicts come from. `loadOperation` finds the stash that has the same version of a file, or else reads `SQUASH_MSG`.
- To stage a file in conflict, call `stageResolved` from `windows/conflictwindow.h`, which warns about conflict markers.
- Changes stay disabled while the merge tool is open, because it changes the index when it closes.
- `tests/test_conflicts.cpp` has a merge tool stub, `setMergeTool`.

## Add a dependency

For a library, such as KF6 SyntaxHighlighting:

1. `CMakeLists.txt`: add the component to `find_package(KF6 ...)`.
2. `src/CMakeLists.txt`: link it, here `KF6::SyntaxHighlighting`.
3. `packaging/app.spec.in`: add `BuildRequires: cmake(KF6SyntaxHighlighting)`. rpmbuild finds the runtime library by itself. If the code needs a minimum KDE Frameworks version, add that to `BuildRequires` and also add `Requires: <package>%{?_isa} >= <version>`, because the library names don't carry one.
4. `README.md`: add the `-devel` package to the `dnf install` line.

The developer's machine may have KDE Frameworks libraries of different versions, and CMake then doesn't find a library whose dependencies are older than itself. This is why the app doesn't use KIO.

For a program the app runs, add `Requires:` in `packaging/app.spec.in`, or `Recommends:` if the app works without it.

## Updates

`Updater` asks GitHub for the latest release, checks the package's SHA-256 checksum against the one that GitHub lists, and lets the system's package manager install it through `pkexec`. `features/help.cpp` has the menu and the notice. A build that isn't in a package never looks by itself, and only offers the release page. GitHub shows releases only if the repository is public.

Tests never use the network: `TestEnvironment` clears the server, and `tests/test_updates.cpp` sets one of its own, with stand-ins for `pkexec` and `dnf`.

## Packaging

- `packaging/build-rpm.sh` fills in `packaging/app.spec.in` from the values at the top of the root `CMakeLists.txt` and builds the last commit into `build/rpm/`. With `--quick`, it leaves out the tests.
- Packages are built with link-time optimisation. `tests/CMakeLists.txt` turns it off for the test programs, because linking each would optimise the whole application again.
- `data/` holds the launcher entry, software-centre metadata and icon. They install under `APP_ID`, which the app also sets as its desktop file name so that Plasma matches windows to the launcher entry.
- `packaging/check-rpm.sh` tests the last commit in throwaway podman containers: build, `rpmlint`, install, open a repository, uninstall. It changes nothing on your machine except for keeping podman's Fedora base image. Run it after changing dependencies or installed files.
- `packaging/build-releases.sh` builds, tests and tries out the packages for Fedora, openSUSE Tumbleweed, Debian, Ubuntu and Arch in containers, from the last commit. openSUSE shares `app.spec.in` with Fedora; `deb.cmake` and `PKGBUILD.in` are for the others. Add a new dependency to all of them, and to `prepare` in the script.
- `.github/workflows/build.yml` builds and tests each push to `main` and each pull request on Fedora 45. It gets its dependencies from `prepare` in `build-releases.sh`.
- `packaging/publish-release.sh` puts those packages on GitHub as a release. Raise `APP_VERSION` first: installed copies offer only a higher one.
- Don't change `APP_ID` once a release is out: launchers and pinned icons refer to it.
- Each package is built with `APP_PACKAGE`, the end of its file name. `Updater` picks the file of a release that ends in it, so the names must not change.
- The licence is MIT: `LICENSE` has the text, `APP_LICENSE` its SPDX id, and `setUpApplication` tells KDE.

## File lists and diffs

These views are shared, and know nothing of the grid or of a commit's parents:

- `DiffPanel` shows one or more comparisons: a `FileList` beside a `FileViewer`. Give it titled groups with `showComparisons`. It reads nothing while hidden, and does nothing if the comparisons are the ones it already shows, unless one of them involves uncommitted work (`Comparison::canChange`), which it reads again. `showFile` shows one file's diff without the list, for a window with lists of its own.
- `FileList` shows groups of `ChangedFile` from any source. `selectedFile()` gives the file and its group's position. It finds the same path again after `setGroups`. With `setMultipleSelection(true)`, use `selectedFiles()` and `selectionChanged`; `selectedFile()` is then the one selected last. Connect to `contextMenuRequested` to offer a menu.
- A group's `path` limits it to one file, which is read with its status and modes, as the File History window does.
- `FileContents` reads a commit's file and shows it in a `FileViewer`, including large files, links and submodules. `Repository::loadTreeFile` finds the file by its path.
- `FileViewer` shows a `FileDiff` as text in its `TextView`, a changed image as pictures, or a description of a change that has neither. `showFile(path, contents)` shows a whole file in the same way. If the file is large, it offers a button instead: on `loadLargeRequested`, call `showFile` again with `evenIfLarge`.
- `pathText(path)` turns a path into text for display. Keep using the original bytes for Git.

- A `Comparison` has a `Revision` on each side: a commit id, `Kind::Index` or `Kind::WorkingDirectory`. Any two can be compared, in either direction.
- With the working directory on the "from" side, `ChangedFile::isFromDisk` is set. An untracked file then exists only on that side, although its status is still `Untracked`.
- A file that a commit has and that is now untracked is listed twice: as deleted, and as untracked.
- A conflicted file is compared with the current branch's version.

`features/diff.cpp` decides what to show for the selected rows. `CompareCommits::sides()` gives the two sides if the user is comparing: two selected rows, or the ones chosen with a command. A chosen comparison ends when the selection changes, but not on a refresh.

### Viewers

- Pass every `FileViewer` to `window->viewerCommands()->addViewer(viewer)`, which gives it the keys and context menu for reading. A window of its own needs its own `ViewerCommands`.
- To add a viewer command, add it in `ViewerCommands::addCommands` and list its id in `commandIds()`. It runs for the viewer that has, or last had, the focus. F3 is `viewer.findNext`: `FindBar::hasSearch()` says whether there is a search to continue.
- `diffOptions()` holds the user's choice of context and whitespace. Read diffs with it. On `diffOptionsChanged`, read the diff again and call `showDiff` without clearing first, so that the reader keeps their place. `DiffPanel` does all this.
- A diff read with `ignoreWhitespace` leaves changes out, so never build a patch from it.
- `TextView::selectedChanges()` and `hunkChanges()` give the changed lines at the selection or the cursor. `DiffPanel::shownDiff()` says what the diff shown compares and how it was read, and is empty while the diff is outdated. A right click moves the cursor to the clicked line.
- For contents, `Repository::loadBlob` reads a blob, and `readWorkingFile` a file on disk.
- `TextColors` sets the syntax and changed-word formats in short steps after the text appears, so wait for them in tests.

`FileDiff::patch` holds the exact bytes from Git. `FileDiff::lines` covers all of them, and entry *n* is text block *n* of the `TextView`. Build patches from `patch`, never from the displayed text, which has carriage returns hidden and undisplayable characters replaced.

In tests, `TextView`'s accessible description gives the kind and numbers of the line the cursor is on.

## File tree

- `FileTree` (`window->fileTree()`) shows a commit's files beside a `FileViewer`. `selectedFile()` is a `TreeFile`: its path, kind and blob id. It is empty for a folder, and also covers the matches of a search.
- `revealFile(path)` selects a file, waiting until the tree is loaded, and says so if the commit doesn't have it. Call `window->showDetailTab(tree)` first.
- To add a command for files to both lists, register it with `.panel = window->diffPanel()->fileList()` and `.menu = MenuId::ChangedFile`. Then call `commands->addPanel(id, window->fileTree())` and `commands->addToMenu(id, MenuId::TreeFile, section)`. In `run` and `isAvailable`, `window->detailTabs()->currentWidget()` says which list the user means. `features/filetree.cpp` has a command for one list.
- The panel's keys also work in its `FileViewer`, unless the viewer has the same key.
- Availability is already updated when the selection in either list or the tab changes.
- `FileTreeModel` works out a folder's rows when they are first needed. Don't go through all of its rows; use `files()` instead.

## Open files in other programs

- `FileTools` has the commands `file.difftool`, `file.edit`, `file.openTemporary` and `file.saveAs`, for the main window and for a window with lists of its own. Give it a list and a function that returns the selected file as a `FileTools::Selection`, as `CommitWindow` does. Then call `addPanel` for each further list and `addViewer` for each viewer that shows the selected file's diff. F3 in a viewer opens the difftool while there is no search.
- `windows/externalprogram.h` starts any other program: `openInEditor`, `openWithDefaultApplication`, `openTerminal` and `startProgram`. They return at once and report only a program that can't be started or fails within ten seconds.
- For a git command that opens a program, use `GitRunner::runTool`. It has no `Request`, so nothing stops it.
- Both let the program outlive the app. Never give such a process a parent or a pipe for its output: the program would end with the app, and with it the user's unsaved work.
- `storedFile(file)` gives the version of a file that Git has, if it isn't only on disk, and `Repository::saveVersion` writes it as a checkout would.
- Tests must never start a real program. Put stubs for `xdg-open` and `konsole` first on `PATH`, as `tests/test_externaltools.cpp` does.

## Filter the grid

- `HistoryFilter` says which part of the history a `RevisionGrid` shows. To change one condition, copy `grid->filter()`, change it and pass it to `grid->setFilter()`, which reads the history again.
- `path` takes the bytes Git printed and matches them literally. It doesn't follow renames.
- Clearing the grid, which happens when another repository opens, also drops the filter.
- `selectCommit(id)` handles a commit the filter leaves out: it becomes `missingCommit()`, `FilterBar` explains it, and clearing the filter selects it.
- `childrenOf(id)` finds only children that are shown, so a filter can shorten the list.
- `RevisionGrid::addBar()` puts a widget above the commits. Use `.panel = grid` for grid commands; they then work in its bars too.

## Add a test

Create `tests/test_<feature>.cpp`:

```cpp
class TestThing : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void showsCommits()
    {
        const TestRepository repository = Fixtures::linear();
        AppDriver app({repository.path()});
        QTRY_COMPARE(app.subjects().size(), 3);
    }
};

APP_TEST_MAIN(TestThing)
#include "test_thing.moc"
```

It also needs these includes: `app/application.h`, `harness/appdriver.h`, `harness/environment.h`, `harness/fixtures.h` and `<QApplication>`.

Tests go through the main window, and check only what a user sees or what `git` reports. Git runs in the background, so wait with `QTRY_COMPARE` or `QTRY_VERIFY`, never a fixed delay. Don't wait for a change to the index with `git status` or `git diff`: they lock the index to refresh it, and the app's own command can then fail. Add `--no-optional-locks`. Run one test with `./build/bin/test_<feature> <function>`.

A slow test holds up the whole suite. If its time goes into many data rows, let CTest run it in several parts at once, as `tests/test_lineselections.cpp` does: add the rows for which `isInThisPart` is true, and set the number of parts in `tests/CMakeLists.txt`. Run by hand, the program does everything.

### Test an action

`tests/test_branchesandtags.cpp` has an example of each.

- **Success:** act through keys or menus, then check the repository with `git`. Wait for the result, since the change runs in the background.
- **Confirmation:** check that `app.confirmation()`, which has everything the dialog says, states the loss. The dialog is called `confirmation`. Its go-ahead button is `confirmButton`. Also test that Enter and Escape both leave the repository unchanged.
- **Failure:** cause a real one, for example with `TestRepository::setHook`, and read the labels `failureMessage` and `failureOutput`.
- **While it runs:** `hold()` makes git wait before it changes a ref, until `release()`. Wait for `isHolding()` before checking anything.

- **Network:** use local bare repositories. `tests/test_fetch.cpp` has stubs that stand in for ssh, an HTTPS login and the password prompt, and that hang. Without a stub of its own, a test's password prompts always fail.

The shared behaviour of `ActionRunner` is tested there already, so other actions don't need to repeat it.

Harness, in `tests/harness/`:

- **`APP_TEST_MAIN`** isolates the process: temporary home and configuration, offscreen platform, UTC, `C.UTF-8`, user "Test User", default branch `main`. The user-level Git configuration is `$HOME/.gitconfig`.
- **`AppDriver`** starts the app with command-line arguments. Settings are deleted when a new test function or data row starts its first `AppDriver`; within one, destroying the driver and creating another is a restart. It has `press(keys)`, `menuItem(menu, item)`, `openWithPicker(path)`, `find<T>(objectName)`, `shows(objectName)`, `title()`, `message()`, `gridColumn(heading)`, `subjects()`, `selectedSubjects()`, `workingRows()`, `selectedWorkingRows()`, `commitIndex(subject)`, `clickCommit(subject, modifiers)`, `openCommitMenu(subject)`, `clickRef(text)`, `doubleClickRef(text)` and `openRefMenu(text)`. For an open context menu, it has `enabledEntries(menu)`, `disabledEntries(menu)` and `choose(menu, entry)`. `find` sees only visible widgets, in any window, and prefers the active one. If the active window may not have the widget yet, check its `window()`. After closing a dialog over a second window, activate that window again before pressing keys. The functions about commits leave out the rows for uncommitted work, so don't use positions in `subjects()` as row numbers: use `commitIndex`. To click one of those rows, pass "Working directory" or "Commit index" as the subject.
- **`TestRepository`** wraps a temporary repository: `git({...})`, `write(file, bytes)`, `commit(subject, author)`, `id(revision)`, `path(relative)`, `setHook(name, script)`. Commits made with it have fixed dates and repeatable ids. A failing git command aborts the test.
- **`Fixtures`** has `empty`, `linear`, `merged`, `conflicting`, `large`, `detachedHead` and `linkedWorktree`. Add one when several test files need it.
- **`newTemporaryDirectory()`** gives an empty folder outside any repository.

## Check performance

```sh
cmake --build build --target benchmark
```

This opens a generated repository of 100,000 commits, and fails if the first rows take a second or more. It also times filters. It isn't part of the normal test run.

- Compare only results of the same kind of build; the benchmark prints which kind it is. The default is an unoptimised Debug build. For figures close to the installed application, configure a second folder with `-DCMAKE_BUILD_TYPE=RelWithDebInfo`.
- Results depend on what else the machine is doing. To compare two versions, run them alternately several times.

`RevisionModel` inserts rows in batches, because a view lays out all its rows again after each insertion. After `append` a commit may not have a row yet, so react to `rowsInserted` instead.
