# 32: Rename the GitHub repository to offshoot

Status: ready-for-agent
Blocked by: none

## What to do

The app is called Offshoot, but its GitHub repository is still `drittich/git-ext`. Rename it to `offshoot`, then point this clone's `origin` at the new address.

```sh
gh repo rename offshoot --repo drittich/git-ext
git remote set-url origin https://github.com/drittich/offshoot.git
```

GitHub redirects the old address for as long as no new repository takes the name `git-ext`.

## Acceptance criteria

- [ ] The repository is at https://github.com/drittich/offshoot
- [ ] `origin` here has the new address for fetch and push, and `git fetch origin` works
- [ ] `main` still tracks `origin/main`
- [ ] Nothing tracked in the repository refers to the old GitHub address

## Out of scope

- Renaming the local folder. It holds the worktrees and build folders, which store absolute paths.
- Pushing commits.
