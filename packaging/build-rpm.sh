#!/bin/bash
# Builds the RPMs from the last commit into build/rpm/.
#
# Usage: packaging/build-rpm.sh [--quick] [rpmbuild-options]
# The default option is -ba (source and binary packages); -bs builds only the source package.
# --quick builds only the binary package and leaves out the tests. Use it for a commit that has passed them.
set -euo pipefail

if [[ ${1:-} == --quick ]]; then
    shift
    set -- -bb --without tests "$@"
fi

cd "$(dirname "$0")/.."

# The name and version have one home: the top of CMakeLists.txt.
app_value()
{
    local value
    value=$(git show HEAD:CMakeLists.txt | sed -nE "s/^set\($1 +\"([^\"]*)\"\).*/\1/p")
    [[ -n $value ]] || { echo "$1 isn't set in CMakeLists.txt" >&2; exit 1; }
    echo "$value"
}

name=$(app_value APP_NAME)
display_name=$(app_value APP_DISPLAY_NAME)
id=$(app_value APP_ID)
version=$(app_value APP_VERSION)
license=$(app_value APP_LICENSE)
repository=$(app_value APP_REPOSITORY)
date=$(LC_ALL=C git log -1 --format=%cd --date=format:'%a %b %d %Y')

if [[ -n $(git status --porcelain) ]]; then
    echo "Note: uncommitted changes are not included in the package." >&2
fi

top=$PWD/build/rpm
rm -rf "$top"
mkdir -p "$top/SOURCES" "$top/SPECS"

git archive --format=tar.gz --prefix="$name-$version/" -o "$top/SOURCES/$name-$version.tar.gz" HEAD \
    -- . ':!.scratch'
git show HEAD:packaging/app.spec.in | sed \
    -e "s|@APP_NAME@|$name|g" \
    -e "s|@APP_DISPLAY_NAME@|$display_name|g" \
    -e "s|@APP_ID@|$id|g" \
    -e "s|@APP_VERSION@|$version|g" \
    -e "s|@APP_LICENSE@|$license|g" \
    -e "s|@APP_REPOSITORY@|$repository|g" \
    -e "s|@DATE@|$date|g" \
    > "$top/SPECS/$name.spec"

[[ $# -gt 0 ]] || set -- -ba
rpmbuild --define "_topdir $top" "$@" "$top/SPECS/$name.spec"
find "$top/SRPMS" "$top/RPMS" -name '*.rpm' 2>/dev/null
