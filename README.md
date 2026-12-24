<div align="center">

<img src="data/app.svg" width="112" alt="">

# Offshoot

**A fast, friendly Git client for the Linux desktop.**

[![Build and test](https://github.com/drittich/offshoot/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/drittich/offshoot/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/drittich/offshoot?color=blue)](https://github.com/drittich/offshoot/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/drittich/offshoot/total?color=blue)](https://github.com/drittich/offshoot/releases)
[![Stars](https://img.shields.io/github/stars/drittich/offshoot?style=flat&color=blue)](https://github.com/drittich/offshoot/stargazers)
[![License: MIT](https://img.shields.io/github/license/drittich/offshoot?color=blue)](LICENSE)

[Install](#install) · [Features](#features) · [Keyboard](#made-for-the-keyboard) · [Build from source](#build-from-source)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/offshoot-dark.png">
  <img src="docs/images/offshoot-light.png" alt="Offshoot with branches, tags and stashes on the left, the commit graph on the right, and the changes of the selected commit below">
</picture>

</div>

See your whole history at a glance, commit exactly the lines you want, and untangle branches without fear. Offshoot is a native app made with Qt and KDE's libraries, and it follows your colours, fonts and icons.

It runs the `git` you already have, so your configuration, hooks, signing and credentials just work.

## Features

- **Explore history.** Browse a coloured commit graph, filter it by message, author, path or date, and compare any two commits, or a commit with your uncommitted work.
- **Read changes easily.** Diffs have syntax colours and highlight the words that changed. File history follows renames, and blame shows where each line came from.
- **Commit with precision.** Stage files, hunks or single lines, amend, or commit and push in one step.
- **Work with branches.** Create, check out, merge, rebase, reset, cherry-pick and revert. When there's a conflict, "ours" and "theirs" are labelled with the real branch or commit.
- **Stay in sync.** Fetch, pull and push with live output, and manage remotes, tags, stashes and worktrees.
- **Never lose work by accident.** Offshoot asks before anything that can lose work, and lists what would be lost.

## Install

Download the package for your distribution from the [latest release](https://github.com/drittich/offshoot/releases/latest), then install it from the folder you saved it in. Packages are for 64-bit PCs (x86-64).

| Distribution | Command |
|---|---|
| Fedora 44 | `sudo dnf install ./offshoot-*.fc44.x86_64.rpm` |
| Fedora 45 | `sudo dnf install ./offshoot-*.fc45.x86_64.rpm` |
| openSUSE Tumbleweed | `sudo zypper install --allow-unsigned-rpm ./offshoot-*.opensuse-tumbleweed.x86_64.rpm` |
| Debian 13 | `sudo apt install ./offshoot_*_debian-13_amd64.deb` |
| Ubuntu 26.04 | `sudo apt install ./offshoot_*_ubuntu-26.04_amd64.deb` |
| Arch Linux | `sudo pacman -U ./offshoot-*-x86_64.pkg.tar.zst` |

Then start Offshoot from the application menu, or run `offshoot [path]` with any folder inside a repository.

Offshoot looks for a new version on GitHub once a day and offers to install it. You can switch that off in the Help menu.

## Made for the keyboard

Everything can be done with the keyboard. A few keys to start with:

| Keys | Action |
|---|---|
| Ctrl+O | Open a repository |
| Ctrl+Space | Commit |
| Ctrl+Down, Ctrl+Up | Pull, push |
| Ctrl+. | Check out a branch |
| Ctrl+B | Create a branch at the selected commit |
| Ctrl+I | Filter commits |
| Ctrl+Shift+G | Go to a commit, branch or tag |

You can change them all in Tools > Settings (Ctrl+,).

## Build from source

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

Run it with `./build/bin/offshoot [path]`.

### Test

```sh
ctest --test-dir build --output-on-failure
```

The tests drive the real window without a display. They use temporary repositories, and never your own configuration.

### Build an RPM

```sh
sudo dnf install rpm-build dnf-plugins-core
packaging/build-rpm.sh -bs                              # source package, which lists the build dependencies
sudo dnf builddep build/rpm/SRPMS/*.src.rpm
packaging/build-rpm.sh                                  # builds, runs the tests and validates the launcher entry
sudo dnf install build/rpm/RPMS/*/offshoot-[0-9]*.rpm
```

`packaging/build-rpm.sh --quick` leaves out the tests, for a commit that has already passed them.

The package contains the last commit, not uncommitted changes. Build it on the machine it's for, or one with the same updates: it won't install where Qt is older. `sudo dnf remove offshoot` uninstalls it and keeps your settings.

## Contribute

Found a bug, or missing something? [Open an issue](https://github.com/drittich/offshoot/issues). To change the code, start with [docs/development.md](docs/development.md), which explains how it's organised. If you like Offshoot, a star helps others find it.

## Licence

[MIT](LICENSE).
