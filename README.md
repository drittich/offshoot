# Git Client

A Git client for Fedora KDE, modelled on [Git Extensions](https://gitextensions.github.io/). "Git Client" is a placeholder name.

It currently opens a local repository, lists its commits with their graph and their branch and tag labels, shows what each commit changed, and shows its branches, remotes, tags and stashes in a searchable tree.

## Build

Install the packages it needs on Fedora:

```sh
sudo dnf install git-core gcc-c++ cmake ninja-build extra-cmake-modules gettext \
    qt6-qtbase-devel kf6-kconfig-devel kf6-kcoreaddons-devel kf6-ki18n-devel \
    kf6-kwidgetsaddons-devel kf6-kxmlgui-devel
```

Then:

```sh
cmake -G Ninja -B build
cmake --build build
```

## Run

```sh
./build/bin/git-client [path]
```

`path` can be any folder inside a repository. Without it, press Ctrl+O to choose one.

## Test

```sh
ctest --test-dir build --output-on-failure
```

The tests drive the real window without a display. They use temporary repositories, and never your own configuration.

See [docs/development.md](docs/development.md) for how the code is organised.
