# Development guide

## Module map

| Folder | Holds | May use |
| --- | --- | --- |
| `src/git/` | `GitRunner` runs git processes. `Request` is the handle to a running read. | Qt only |
| `src/repository/` | `Repository`, the UI's only way to Git, and plain structs such as `Commit`. Command lines and parsing stay here. | `git/` |
| `src/graph/` | `GraphLayout` arranges commits into the lanes and lines of the commit graph. | Qt Core only |
| `src/views/` | Widgets that several windows share, such as `RevisionGrid`. They know nothing of the windows. | `repository/`, `graph/` |
| `src/windows/` | `MainWindow`: holds the open repository, HEAD, title, message banner and panels. | everything |
| `src/features/` | One file per feature: registers its commands, opens its dialogs, connects its panels. | everything |
| `src/app/` | Startup, `CommandRegistry`, `RecentRepositories` (stored settings) and the generated `appinfo.h`. | |

`src/**` and `tests/test_*.cpp` are globbed, so a new file needs no CMake edit. The application's name is set at the top of the root `CMakeLists.txt`; in C++ use `AppInfo`, never a literal.

## Add a command

1. Create `src/features/<feature>.cpp` with a function like `addRepositoryCommands(MainWindow *)`.
2. Declare it in `features.h` and call it in `features.cpp`.
3. In it, call `window->commands()->add({...})`. `repositorycommands.cpp` is the example.

- `id` is `<area>.<verb>`. It is the key for stored shortcuts, so don't change it later.
- `menu`, `section` and `inToolBar` place the command. For a context menu, use `menu->addAction(commands->action(id))`. For a submenu, call `setMenu` on the action that `add` returns, as `addRecentMenu` does.
- `isAvailable` disables the command when it doesn't apply. It is evaluated again after a repository opens and after each refresh. If it depends on anything else, such as the selection, call `updateAvailability()` when that changes.
- `MenuId::Commit` is the context menu of the grid's commits, and `MenuId::CopyCommit` its Copy to Clipboard submenu. For entries that depend on the commit, connect to `aboutToShow` of `commands->menu(MenuId::Commit)`.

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

## Add a repository read

1. Declare a method on `Repository` that takes a `Callback<T>` and returns a `Request`. Implement it in its own file, as `history.cpp` does.
2. Run git with `m_git.run(request, arguments, finished, output)`. Pass `output` only to parse while git is still running.
3. Return `std::unexpected(result.error)` on failure, so the UI can show the command and its output.

- Use plumbing or `-z` formats, and options that override the user's configuration. Put `--` before paths.
- Arguments are `QByteArray`. Keep file paths as the bytes git printed; converting them to `QString` and back can corrupt them.
- Capture `m_git` by value and the request as a `std::weak_ptr`, never `this`. A read may outlive the `Repository`.
- For several commands in a row, call `run` again from `finished` with the same request (see `loadHead`).

The caller keeps the `Request` in a member. Starting the next read by assigning over it cancels the old one, and none of the old callbacks run. Don't add your own staleness checks.

`GitRunner` is set up for reads only: optional locks are off, and dropping the `Request` stops git. Actions that change the repository need their own path, which ticket 16 adds.

## Window layout

`MainWindow` has `RefsTree` on the left (object name `leftPanel`), the revision grid at the top right and the `detailTabs()` below it. Sizes and the left panel's visibility are saved in the `Layout` settings group.

- To add a tab, call `window->detailTabs()->addTab(...)` from your feature function. Its focus command calls `window->showDetailTab(widget)`; `layoutcommands.cpp` has the others.
- To follow the selection, connect to `RevisionGrid::selectedCommitChanged` and read `selectedCommit()`, as `commitdetails.cpp` does. It is also emitted after a refresh, so there is no need to connect to `refreshed` as well. With several rows selected, it is the latest one.
- After loading, the grid selects the commits selected before, in the same order, or else HEAD. A refresh keeps the old rows until the new ones reach the place the user is at, so rows don't jump. Scrolled to the top, the grid stays there and shows new commits.

## Add a panel

1. Write a widget in `src/views/`. Give each control a user would look for an `objectName`, and an accessible name where it has no visible label.
2. Create it from your feature function, or in `MainWindow` if it is part of the fixed layout.
3. On `MainWindow::repositoryChanged`, clear it and cancel its requests. `repository()` is null if the repository was closed. On `MainWindow::refreshed`, reload from `repository()` and `head()`.
4. Report failures with `MainWindow::showError(message, error)`. A third argument adds a button that offers a remedy.

## Branches, tags and stashes

- `Repository::loadRefs` reads them all into `Refs`. Give Git a ref's `fullName`, not its `name`, which can be ambiguous.
- `RefsTree` reloads on every refresh and emits `loaded(refs)` for anything else that needs them. `RevisionModel::RefsRole` gives the refs on one commit.
- `RevisionGrid::selectCommit(id)` selects a commit, waiting for it if the history is still loading.
- A stash's `stash@{n}` changes when another is added or dropped; its `commit` doesn't.

## Move around the grid

- To go to a commit, call `RevisionGrid::selectCommit(id)`. If the grid can't show it, the user is told: by the filter's notice, or by `commitNotFound`, which `gridnavigation.cpp` turns into a message.
- `Repository::findCommit` turns a SHA or ref name that the user typed into a commit.
- Every selected commit is added to the Back and Forward history, whatever selected it.
- `QuickSearch` takes the letters typed in the grid. A single-letter shortcut with `.panel = grid` would win over it, so don't add one.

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

Tests go through the main window, and check only what a user sees or what `git` reports. Git runs in the background, so wait with `QTRY_COMPARE` or `QTRY_VERIFY`, never a fixed delay. Run one test with `./build/bin/test_<feature> <function>`.

Harness, in `tests/harness/`:

- **`APP_TEST_MAIN`** isolates the process: temporary home and configuration, offscreen platform, UTC, `C.UTF-8`, user "Test User", default branch `main`. The user-level Git configuration is `$HOME/.gitconfig`.
- **`AppDriver`** starts the app with command-line arguments. Settings are deleted when a new test function or data row starts its first `AppDriver`; within one, destroying the driver and creating another is a restart. It has `press(keys)`, `menuItem(menu, item)`, `openWithPicker(path)`, `find<T>(objectName)`, `shows(objectName)`, `title()`, `message()`, `gridColumn(heading)`, `subjects()`, `selectedSubjects()`, `clickCommit(subject, modifiers)` and `openCommitMenu(subject)`. `find` sees only visible widgets, in any window.
- **`TestRepository`** wraps a temporary repository: `git({...})`, `write(file, bytes)`, `commit(subject, author)`, `id(revision)`, `path(relative)`. Commits made with it have fixed dates and repeatable ids. A failing git command aborts the test.
- **`Fixtures`** has `empty`, `linear`, `merged`, `large`, `detachedHead` and `linkedWorktree`. Add one when several test files need it.
- **`newTemporaryDirectory()`** gives an empty folder outside any repository.

## Check performance

```sh
cmake --build build --target benchmark
```

This opens a generated repository of 100,000 commits, and fails if the first rows take a second or more. It also times filters. It isn't part of the normal test run.

- Compare only results of the same kind of build; the benchmark prints which kind it is. The default is an unoptimised Debug build. For figures close to the installed application, configure a second folder with `-DCMAKE_BUILD_TYPE=RelWithDebInfo`.
- Results depend on what else the machine is doing. To compare two versions, run them alternately several times.

`RevisionModel` inserts rows in batches, because a view lays out all its rows again after each insertion. After `append` a commit may not have a row yet, so react to `rowsInserted` instead.
