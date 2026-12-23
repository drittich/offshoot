#!/bin/bash
# Publishes the packages in build/releases/ as a release on GitHub, where installed copies find it.
# Run packaging/build-releases.sh first. Needs the GitHub CLI, logged in.
#
# Usage: packaging/publish-release.sh [gh-release-options]     (such as --draft or --notes "…")
set -euo pipefail
cd "$(dirname "$0")/.."

fail()
{
    echo "$*" >&2
    exit 1
}

value()
{
    git show HEAD:CMakeLists.txt | sed -nE "s/^set\($1 +\"([^\"]*)\"\).*/\1/p"
}

name=$(value APP_NAME)
version=$(value APP_VERSION)
repository=$(value APP_REPOSITORY)
commit=$(git rev-parse HEAD)
shopt -s nullglob
built=(build/releases/logs/*.commit)
[[ ${#built[@]} -gt 0 ]] || fail "There are no packages. Run packaging/build-releases.sh first."
for file in "${built[@]}"; do
    [[ $(< "$file") == "$commit" ]] || fail "The package for $(basename "$file" .commit) isn't from the last commit. Run packaging/build-releases.sh again."
done
files=(build/releases/"$name"[-_]"$version"[-_]*)
[[ ${#files[@]} -eq ${#built[@]} ]] || fail "There are ${#files[@]} packages of version $version from ${#built[@]} builds. Empty build/releases/ and build again."
[[ -n $(gh api "repos/$repository/commits/$commit" --jq .sha 2> /dev/null) ]] || fail "Push the last commit to GitHub first."
[[ $(gh repo view "$repository" --json visibility --jq .visibility) == PUBLIC ]] || echo "Note: the repository is private, so installed copies can't find this release." >&2

[[ $# -gt 0 ]] || set -- --generate-notes
gh release create "v$version" "${files[@]}" --repo "$repository" --target "$commit" --title "$version" "$@"
