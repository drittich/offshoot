# 01: Open a repository and see its commits

Status: ready-for-agent
Blocked by: None (can start immediately)
Spec: ../spec.md (user stories 1, 2, 3, 4, 9, 10, 11, 15, 19)

## What to build

I can start the app, open a local repository from a folder picker or the command line, and see its commits listed with subject, author, date and short SHA. This first slice also establishes the build, the asynchronous Git access, the command registry and the main-window test harness that every later ticket uses.

## Acceptance criteria

- [x] The project builds with CMake using Qt 6 Widgets and KDE Frameworks 6; the README lists the Fedora packages needed and the build, run and test commands
- [x] Ctrl+O and a command-line path both open a repository; a subfolder opens its containing repository
- [x] A folder that isn't a repository gives a clear message and leaves the current view intact
- [x] Linked worktrees and detached HEAD open correctly; a repository with no commits shows an explanatory empty state
- [x] The window title shows the repository and current branch, or that HEAD is detached
- [x] F5 picks up commits made outside the app
- [x] Git runs asynchronously with argument lists, a fixed locale, NUL-delimited output, no terminal prompts and no optional locks for reads; results from a superseded request are discarded
- [x] The test harness drives the real main window offscreen against temporary repositories created with real Git, isolated from the developer's home and Git configuration, and runs through CTest
- [x] The application name is defined in one place

## Comments

- The placeholder name is "Git Client" (`git-client`), set at the top of the root `CMakeLists.txt`.
- The grid shows commits reachable from local branches, remote branches, tags and HEAD. It leaves out `refs/stash`, whose internal commits would look like ordinary history.
- Bare repositories open too, using the Git directory as the root.
- The command registry has no panel-scoped shortcuts yet, because this ticket has no panel commands. `docs/development.md` explains what the first ticket to need them must handle.
