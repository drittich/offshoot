#!/bin/bash
# Checks the RPM end to end in throwaway Fedora containers: build from a clean checkout, validate,
# install, open a repository, uninstall. Nothing is installed on this machine.
#
# Usage: packaging/check-rpm.sh [fedora-release]     (needs podman; tests the last commit)
# Set RPM_BUILD_NCPUS to limit how many processors the build and tests use.
set -euo pipefail

if [[ ${1:-} != --in-container ]]; then
    source_dir=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
    image=registry.fedoraproject.org/fedora:${1:-$(rpm -E %fedora)}
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    git clone --quiet --no-hardlinks "$source_dir" "$work/checkout"
    # Two containers, so that a missing runtime dependency isn't hidden by the build dependencies.
    for step in build install; do
        echo "== $step"
        podman run --rm --init --env RPM_BUILD_NCPUS="${RPM_BUILD_NCPUS:-}" -v "$work:/work:Z" "$image" /work/checkout/packaging/check-rpm.sh --in-container "$step"
    done
    echo "== all checks passed"
    exit
fi

fail()
{
    echo "FAILED: $*" >&2
    exit 1
}

dnf_quiet()
{
    dnf -y --quiet --setopt=install_weak_deps=False "$@"
}

rpms=/work/checkout/build/rpm

check_build()
{
    dnf_quiet install git-core rpm-build rpmlint
    cd /work/checkout
    packaging/build-rpm.sh -bs
    dnf_quiet builddep "$rpms"/SRPMS/*.src.rpm
    # Runs the test suite and the launcher entry and metadata validators too.
    packaging/build-rpm.sh
    rpmlint --strict --config packaging/rpmlint.toml "$rpms"/SRPMS/*.rpm "$rpms"/RPMS/*/*.rpm
}

# Everything outside home folders that installing and running the app could add.
system_files()
{
    find / -xdev \( -path /proc -o -path /sys -o -path /dev -o -path /work -o -path /home -o -path /tmp \
        -o -path /run -o -path /var/cache -o -path /var/log -o -path /var/lib/dnf -o -path /usr/lib/sysimage \) -prune -o -print | sort
}

as_tester()
{
    chroot --userspec=tester:tester / env HOME=/home/tester "$@"
}

check_install()
{
    local rpm name desktop icon
    rpm=$(find "$rpms/RPMS" -name '*.rpm' ! -name '*-debug*')
    name=$(rpm -qp --queryformat '%{NAME}' "$rpm")

    rpm -qp --requires "$rpm" | grep -q '^git-core' || fail "the package doesn't require Git"

    # The dependencies and the test user go in first, so that the comparison below sees only the app's own files.
    mapfile -t dependencies < <(rpm -qp --requires "$rpm" | grep -v '^rpmlib(')
    dnf_quiet install "${dependencies[@]}"
    useradd tester
    system_files > /tmp/before
    dnf_quiet install "$rpm"

    desktop=$(rpm -ql "$name" | grep '/applications/.*\.desktop$') || fail "no launcher entry"
    grep -Eqi '^Keywords=(.*;)?git;' "$desktop" || fail "searching the application menu for 'git' wouldn't find it"
    icon=$(sed -n 's/^Icon=//p' "$desktop")
    rpm -ql "$name" | grep -q "/icons/hicolor/scalable/apps/$icon.svg$" || fail "no icon for the launcher entry"

    # Test tools come from their own root, so they can't supply something the app forgot to require.
    dnf_quiet --installroot=/tmp/tools --use-host-config install xorg-x11-server-Xvfb xdotool
    as_tester git init --quiet --initial-branch=trunk /home/tester/sample-repository
    as_tester git -C /home/tester/sample-repository \
        -c user.name=Tester -c user.email=tester@example.org commit --quiet --allow-empty -m First

    chroot /tmp/tools Xvfb :99 -listen tcp -nolisten unix -ac > /tmp/xvfb.log 2>&1 &
    local xvfb=$!
    # Start it the way the launcher does: with the command in the launcher entry.
    local command
    command=$(sed -n 's/^Exec=\([^ ]*\).*/\1/p' "$desktop")
    as_tester DISPLAY=127.0.0.1:99 QT_QPA_PLATFORM=xcb timeout 120 "$command" /home/tester/sample-repository/ > /tmp/app.log 2>&1 &
    local app=$! title=
    for _ in {1..60}; do
        title=$(chroot /tmp/tools env DISPLAY=127.0.0.1:99 xdotool search --onlyvisible --name sample-repository getwindowname 2>/dev/null) && break
        sleep 0.5
    done
    [[ $title == *sample-repository*trunk* ]] || { cat /tmp/xvfb.log /tmp/app.log; fail "the repository didn't open; title: '$title'"; }
    echo "Opened: $title"
    chroot /tmp/tools env DISPLAY=127.0.0.1:99 \
        xdotool search --onlyvisible --name sample-repository windowfocus --sync
    chroot /tmp/tools env DISPLAY=127.0.0.1:99 xdotool key ctrl+q
    wait "$app" || { status=$?; cat /tmp/app.log; fail "the app didn't close cleanly (exit code $status)"; }
    kill "$xvfb"
    wait "$xvfb" || true

    dnf_quiet remove --no-autoremove "$name"
    system_files > /tmp/after
    local leftovers
    leftovers=$(comm -13 /tmp/before /tmp/after)
    [[ -z $leftovers ]] || fail "uninstalling left behind: $leftovers"
    echo "Left in the user's home:"
    find /home/tester -newer /tmp/before -type f ! -path '*/sample-repository/*' ! -name '.bash*'
}

"check_$2"
