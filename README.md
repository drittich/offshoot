# Offshoot

A Git client for Fedora KDE, modelled on [Git Extensions](https://gitextensions.github.io/).

It currently opens a local repository, lists its commits with their graph and their branch and tag labels, shows what each commit changed with syntax colours and search, and shows its branches, remotes, tags and stashes in a searchable tree.

Everything can be done with the keyboard. The keys are those of Git Extensions, and you can change them in Tools > Settings (Ctrl+,).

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

## Install as an RPM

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
