#!/bin/bash
# Builds, tests and tries out the packages of a release, each in a container of its distribution. Nothing is
# installed on this machine, except podman's images. Uses the last commit.
#
# Usage: packaging/build-releases.sh [distribution...]     (all of them by default; needs podman)
# The packages end up in build/releases/, and what each build wrote in build/releases/logs/.
# JOBS is how many processors to use in all, and AT_ONCE how many distributions to build at the same time.
set -euo pipefail

all=(fedora-44 fedora-45 opensuse-tumbleweed debian-13 ubuntu-26.04 arch)

image_of()
{
    case $1 in
        fedora-*) echo "registry.fedoraproject.org/fedora:${1#fedora-}" ;;
        opensuse-tumbleweed) echo registry.opensuse.org/opensuse/tumbleweed:latest ;;
        debian-*) echo "docker.io/library/debian:${1#debian-}" ;;
        ubuntu-*) echo "docker.io/library/ubuntu:${1#ubuntu-}" ;;
        arch) echo docker.io/library/archlinux:latest ;;
        *) echo "Unknown distribution: $1. Known are: ${all[*]}" >&2; return 1 ;;
    esac
}

app_value()
{
    sed -nE "s/^set\($1 +\"([^\"]*)\"\).*/\1/p" CMakeLists.txt
}

# Inside a container: installs what a build needs. The result is kept as an image.
prepare()
{
    # A recipe without its values is enough to read the dependencies from.
    sed -E 's/@[A-Z_]+@/1/g; /^%changelog/,$d' packaging/app.spec.in > /tmp/app.spec
    case $1 in
        fedora-*)
            dnf -y --quiet --setopt=install_weak_deps=False install git-core rpm-build dnf5-plugins
            dnf -y --quiet --setopt=install_weak_deps=False builddep /tmp/app.spec
            ;;
        opensuse-*)
            zypper --quiet --gpg-auto-import-keys refresh
            zypper --quiet --non-interactive install --no-recommends git-core rpm-build
            # Twice, because the names of some depend on macros that the first ones bring.
            for _ in 1 2; do
                rpmspec --query --buildrequires /tmp/app.spec | sed 's/ >= /=>/; s/=>/>=/' > /tmp/requires
                mapfile -t requires < /tmp/requires
                zypper --quiet --non-interactive install --no-recommends "${requires[@]}"
            done
            ;;
        debian-* | ubuntu-*)
            export DEBIAN_FRONTEND=noninteractive
            apt-get -qq update
            apt-get -qq install --no-install-recommends cmake desktop-file-utils dpkg-dev extra-cmake-modules file fonts-dejavu-core g++ gettext git \
                libkf6config-dev libkf6coreaddons-dev libkf6i18n-dev libkf6syntaxhighlighting-dev libkf6widgetsaddons-dev \
                libkf6xmlgui-dev libglib2.0-bin ninja-build qt6-base-dev qt6-svg-plugins xdg-utils > /dev/null
            ;;
        arch)
            pacman -Syu --noconfirm --needed base-devel cmake desktop-file-utils extra-cmake-modules git kconfig kcoreaddons ki18n \
                kwidgetsaddons kxmlgui ninja qt6-base qt6-svg syntax-highlighting ttf-dejavu xdg-utils > /dev/null
            useradd --create-home builder
            ;;
    esac
}

# Inside a container: builds and tests the package, and puts it in /out.
build()
{
    local name version
    name=$(app_value APP_NAME)
    version=$(app_value APP_VERSION)
    case $1 in
        fedora-*)
            packaging/build-rpm.sh -bb
            cp build/rpm/RPMS/*/"$name-$version"-*.rpm /out/
            ;;
        opensuse-*)
            packaging/build-rpm.sh -bb
            cp build/rpm/RPMS/x86_64/"$name-$version"-1.x86_64.rpm "/out/$name-$version-1.$1.x86_64.rpm"
            ;;
        debian-* | ubuntu-*)
            cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr -DAPP_PACKAGE="$1_amd64.deb"
            cmake --build build -j "$NPROC"
            ctest --test-dir build -j "$NPROC" --output-on-failure --exclude-regex '^appstreamtest$'
            (cd build && cpack -G DEB)
            # Without the tool that finds them, cpack leaves out the libraries and only mentions it.
            dpkg-deb --field build/*.deb Depends | grep -q libkf6 || { echo "The package doesn't name the libraries it needs" >&2; exit 1; }
            cp build/*.deb /out/
            ;;
        arch)
            mkdir /tmp/package
            git archive --format=tar.gz --prefix="$name-$version/" -o "/tmp/package/$name-$version.tar.gz" HEAD -- . ':!.scratch'
            sed -e "s|@APP_NAME@|$name|; s|@APP_VERSION@|$version|; s|@APP_LICENSE@|$(app_value APP_LICENSE)|" \
                -e "s|@APP_REPOSITORY@|$(app_value APP_REPOSITORY)|" packaging/PKGBUILD.in > /tmp/package/PKGBUILD
            chown -R builder /tmp/package
            (cd /tmp/package && su builder -c "NPROC=$NPROC MAKEFLAGS=-j$NPROC makepkg --nodeps")
            cp /tmp/package/*.pkg.tar.zst /out/
            ;;
    esac
}

# Inside a fresh container, so that a missing dependency shows: installs the package as the updater does, and runs the app.
try()
{
    local name version suffix package
    name=$(app_value APP_NAME)
    version=$(app_value APP_VERSION)
    case $1 in
        fedora-*) suffix=".fc${1#fedora-}.x86_64.rpm" ;;
        opensuse-*) suffix="$1.x86_64.rpm" ;;
        debian-* | ubuntu-*) suffix="$1_amd64.deb" ;;
        arch) suffix=x86_64.pkg.tar.zst ;;
    esac
    package=$(echo /out/*"$suffix")
    case $1 in
        fedora-*) dnf -y --quiet install "$package" ;;
        opensuse-*) zypper --quiet --gpg-auto-import-keys refresh; zypper --quiet --non-interactive install --allow-unsigned-rpm "$package" ;;
        debian-* | ubuntu-*) apt-get -qq update; DEBIAN_FRONTEND=noninteractive apt-get -qq install --assume-yes "$package" > /dev/null ;;
        arch) pacman -Syu --noconfirm > /dev/null; pacman --upgrade --noconfirm "$package" > /dev/null ;;
    esac
    grep -qaF "$suffix" "/usr/bin/$name" || { echo "The app doesn't know that its updates end in $suffix" >&2; exit 1; }
    # Not with find, which openSUSE's image doesn't have.
    compgen -G '/usr/lib*/qt6/plugins/iconengines/libqsvgicon.so' > /dev/null ||
        compgen -G '/usr/lib/*/qt6/plugins/iconengines/libqsvgicon.so' > /dev/null || { echo "Icons can't be shown: no SVG plugin" >&2; exit 1; }
    export QT_QPA_PLATFORM=offscreen
    [[ $("$name" --version) == "$name $version" ]]
    # It has to keep running with a repository open.
    git init --quiet /tmp/sample
    git -C /tmp/sample -c user.name=Tester -c user.email=tester@example.org commit --quiet --allow-empty -m First
    local status=0
    timeout 5 "$name" /tmp/sample || status=$?
    [[ $status == 124 ]] || { echo "The app ended with $status" >&2; exit 1; }
}

if [[ ${1:-} == --in-container ]]; then
    git config --global --add safe.directory '*' 2> /dev/null || true
    cd /source
    "$2" "$3"
    exit
fi

cd "$(dirname "$0")/.."
targets=("$@")
[[ $# -gt 0 ]] || targets=("${all[@]}")
for target in "${targets[@]}"; do
    image_of "$target" > /dev/null
done
[[ -z $(git status --porcelain) ]] || echo "Note: uncommitted changes are not included in the packages." >&2

at_once=${AT_ONCE:-3}
processors=$((${JOBS:-$(nproc)} / at_once))
out=$PWD/build/releases
mkdir -p "$out/logs"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

make_package()
{
    local target=$1 image name
    image=$(image_of "$target")
    name=$(app_value APP_NAME)
    # Images are kept for as long as what they are made from stays the same.
    local prepared
    prepared=localhost/$name-build-$target:$(cat packaging/app.spec.in packaging/build-releases.sh | sha256sum | cut -c1-12)
    git clone --quiet --no-hardlinks . "$work/$target"
    mkdir "$work/$target-out"
    local run=(podman run --init --env "NPROC=$processors" --env "RPM_BUILD_NCPUS=$processors" --env "CMAKE_BUILD_PARALLEL_LEVEL=$processors"
        --volume "$work/$target:/source:Z" --volume "$work/$target-out:/out:Z")
    local script=(/source/packaging/build-releases.sh --in-container)
    if ! podman image exists "$prepared"; then
        podman rm --force --ignore "$name-prepare-$target" > /dev/null
        "${run[@]}" --name "$name-prepare-$target" "$image" "${script[@]}" prepare "$target"
        podman commit --quiet "$name-prepare-$target" "$prepared"
        podman rm "$name-prepare-$target" > /dev/null
    fi
    "${run[@]}" --rm "$prepared" "${script[@]}" build "$target"
    "${run[@]}" --rm "$image" bash -c "command -v git > /dev/null || true; exec bash ${script[*]} try $target"
    cp "$work/$target-out"/* "$out/"
    git rev-parse HEAD > "$out/logs/$target.commit"
}

failed=0
for target in "${targets[@]}"; do
    while (($(jobs -rp | wc -l) >= at_once)); do
        wait -n || true
    done
    (
        start=$SECONDS
        rm -f "$out/logs/$target.commit"
        # In a shell of its own, because "set -e" has no effect in a condition.
        (set -e; make_package "$target") > "$out/logs/$target.log" 2>&1 &
        if wait $!; then
            echo "$target: done in $((SECONDS - start)) s"
        else
            echo "$target: FAILED, see build/releases/logs/$target.log"
        fi
    ) &
done
wait
for target in "${targets[@]}"; do
    [[ -f $out/logs/$target.commit ]] || failed=1
done
ls -l "$out" | grep -v logs
exit $failed
