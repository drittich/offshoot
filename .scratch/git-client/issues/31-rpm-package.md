# 31: RPM package and launcher entry

Status: resolved
Blocked by: 01
Spec: ../spec.md (user stories 132)

## What to build

I can install the app on Fedora as an RPM and start it from the application launcher.

## Acceptance criteria

- [x] An RPM builds from a clean checkout with documented commands and declares its runtime dependencies, including Git
- [x] Installing it adds a launcher entry with an original icon; Git Extensions' name and artwork aren't used
- [x] The launcher entry and package metadata pass Fedora's standard validation tools
- [x] The installed app opens a repository, and uninstalling leaves nothing behind except user settings
- [x] If the app name is still undecided, the placeholder is used and noted in this ticket's comments

## Comments

- The name is still undecided, so the package is `git-client`, shown as "Git Client". The ID that names the launcher entry and icon is `org.example.gitclient`, on a domain reserved for examples. All are set at the top of `CMakeLists.txt`. Change the ID before the package is shared, because it is awkward to change later.
- No licence has been chosen. The package says `LicenseRef-proprietary`, which isn't a licence Fedora accepts. The metainfo file itself is marked CC0-1.0, as software centres need a permissive licence for it. (Update, 2026-12-23: the project owner chose the MIT licence, and the package now says so.)
- `desktop-file-validate` passes. `appstreamcli` passes with its missing-homepage warning lowered to information. `rpmlint` passes with four findings accepted in `packaging/rpmlint.toml`: the licence, no URL, no source URL and no manual page.
- Not checked by hand: how the launcher entry and icon look in a live Plasma session.
- The app is named Offshoot (decided by the project owner on 2026-12-23), replacing the placeholder. It must be found by searching the application menu for "git", which its launcher keywords provide. The app ID's domain (`org.example`) and the licence are still placeholders.
