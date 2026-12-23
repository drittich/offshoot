# 31: RPM package and launcher entry

Status: ready-for-agent
Blocked by: 01
Spec: ../spec.md (user stories 132)

## What to build

I can install the app on Fedora as an RPM and start it from the application launcher.

## Acceptance criteria

- [ ] An RPM builds from a clean checkout with documented commands and declares its runtime dependencies, including Git
- [ ] Installing it adds a launcher entry with an original icon; Git Extensions' name and artwork aren't used
- [ ] The launcher entry and package metadata pass Fedora's standard validation tools
- [ ] The installed app opens a repository, and uninstalling leaves nothing behind except user settings
- [ ] If the app name is still undecided, the placeholder is used and noted in this ticket's comments
