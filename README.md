# Offshoot

A Git client for the Linux desktop, made with KDE's libraries.

It uses the installed `git`, so your configuration, hooks and credentials apply. With it you can:

- browse the commit graph, filter it, and compare any two commits or your uncommitted work
- see each commit's changes with syntax colours, its files, and the history and blame of a file
- stage files, hunks or single lines, commit, amend, and commit and push in one step
- create, check out, merge, rebase and reset branches, cherry-pick and revert commits, and resolve conflicts
- fetch, pull and push, and manage remotes, tags, stashes and worktrees

It asks before anything that can lose work, and lists what would be lost.

Everything can be done with the keyboard. You can change the keys in Tools > Settings (Ctrl+,).

## Build

Install the packages it needs on Fedora:

```sh
sudo dnf install git-core gcc-c++ cmake ninja-build extra-cmake-modules gettext \
    qt6-qtbase-devel kf6-kconfig-devel kf6-kcoreaddons-devel kf6-ki18n-devel \
    kf6-kwidgetsaddons-devel kf6-kxmlgui-devel kf6-syntax-highlighting-devel
```

Then:

```sh
cmake -G Ninja -B build
cmake --build build
```

## Run

```sh
./build/bin/offshoot [path]
```

`path` can be any folder inside a repository. Without it, press Ctrl+O to choose one.

## Install

The [releases](https://github.com/drittich/offshoot/releases) have packages for 64-bit PCs with Fedora 44 and 45, openSUSE Tumbleweed, Debian 13, Ubuntu 26.04 and Arch Linux. An installed package looks for a new version once a day, tells you, and installs it if you agree. You can switch that off in the Help menu, which also shows the version.

## Build an RPM

```sh
sudo dnf install rpm-build dnf-plugins-core
packaging/build-rpm.sh -bs                              # source package, which lists the build dependencies
sudo dnf builddep build/rpm/SRPMS/*.src.rpm
packaging/build-rpm.sh                                  # builds, runs the tests and validates the launcher entry
sudo dnf install build/rpm/RPMS/*/offshoot-[0-9]*.rpm
```

`packaging/build-rpm.sh --quick` leaves out the tests, for a commit that has already passed them.

The package contains the last commit, not uncommitted changes. Build it on the machine it's for, or one with the same updates: it won't install where Qt is older. `sudo dnf remove offshoot` uninstalls it and keeps your settings.

## Test

```sh
ctest --test-dir build --output-on-failure
```

The tests drive the real window without a display. They use temporary repositories, and never your own configuration.

See [docs/development.md](docs/development.md) for how the code is organised.

## Licence

[MIT](LICENSE). The screenshots in `examples/` show other programs, and are not covered by it.
