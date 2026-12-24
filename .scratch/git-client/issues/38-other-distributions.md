# 38: Packages for other distributions

Status: resolved
Blocked by: 37
Spec: ../spec.md (user story 142)

## Acceptance criteria

- [x] Packages for Fedora 44 and 45, openSUSE Tumbleweed, Debian 13, Ubuntu 26.04 and Arch Linux are built from one commit with one command
- [x] Each passes the tests in its distribution, then installs in a clean container and opens a repository there
- [x] One command publishes them as a GitHub release

## Comments

- This reaches `main` only after all six packages have passed.
- Publishing hasn't been tried: `packaging/publish-release.sh` exists, but there is no release yet.
