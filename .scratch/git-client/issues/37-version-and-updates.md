# 37: Version and updates

Status: resolved
Blocked by: 30, 31
Spec: ../spec.md (user stories 139, 140, 141)

## Acceptance criteria

- [x] Help > About shows the version
- [x] `--license` and the other options of KDE's libraries work and end the app
- [x] The app looks for a newer release at most once a day, and when asked; the daily check can be switched off
- [x] It downloads the package for this distribution, checks its checksum, and installs it with the system's package manager after a password
- [x] A damaged download, a refused password and a failed installation change nothing and are explained

## Comments

- Nothing is installed without a click, because the system asks for a password.
- The packages aren't signed. The checksum comes from GitHub over an encrypted connection, so it protects against damage, not against someone who controls the GitHub account.
- Updates need a public repository. While it is private, the check says that no release has been published.
- Installing a real update hasn't been tried: there is no release yet. Tests use a local server and stand-ins for `pkexec` and `dnf`.
