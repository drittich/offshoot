# 27: Fetch and manage remotes

Status: ready-for-agent
Blocked by: 16
Spec: ../spec.md (user stories 114, 117, 121, 122, 123)

## What to build

I can manage remotes and fetch from them, seeing progress and answering credential prompts graphically.

## Acceptance criteria

- [x] One or all remotes can be fetched, optionally pruning; Ctrl+Shift+Down is quick fetch
- [x] Remotes can be added, edited, renamed and removed; removal needs confirmation
- [x] Network operations show live output and can be cancelled, leaving the repository usable
- [x] Credential requests appear in a graphical prompt, tested with a stub askpass program; a cancelled prompt fails cleanly rather than hanging
- [x] No credentials are stored by the app or shown in command output, including any embedded in a remote's URL
- [x] Tests use local bare repositories only
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Quick fetch uses the current branch's remote, else the only one, else `origin`. If none of these exist, it opens the fetch dialog. Quick fetch follows the configuration on pruning; the dialog starts from the configured value and does what its checkbox says.
- While a network command runs, a dialog shows its output. It isn't modal, so browsing goes on. Closing it cancels the command.
- Cancelling asks git, ssh and any open password prompt to end, so that git removes its lock files. After five seconds they are killed, which can leave a lock file; that is reported, never deleted.
- Closing the window during a network command waits for it, as for any change, but offers "Cancel and Close". Other changes still can't be cancelled, so a hook that hangs keeps the window open.
- An address that contains a password isn't accepted for a new or changed remote, because Git would store it unencrypted. One that is already configured is kept but never shown.
- The user name in an http address is hidden in output and in the list, because it may be an access token. It is shown when the remote is edited.
- Passwords are asked for by the program in `SSH_ASKPASS`, else `ksshaskpass`, else another `ssh-askpass`. The user's `GIT_ASKPASS` and `core.askPass` still win. `ksshaskpass` can itself store passwords in KWallet if the user asks it to.
- If a remote has several addresses, only the first can be edited here.
- The remotes in the left panel have no context menu yet.
