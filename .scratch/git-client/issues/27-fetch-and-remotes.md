# 27: Fetch and manage remotes

Status: ready-for-agent
Blocked by: 16
Spec: ../spec.md (user stories 114, 117, 121, 122, 123)

## What to build

I can manage remotes and fetch from them, seeing progress and answering credential prompts graphically.

## Acceptance criteria

- [ ] One or all remotes can be fetched, optionally pruning; Ctrl+Shift+Down is quick fetch
- [ ] Remotes can be added, edited, renamed and removed; removal needs confirmation
- [ ] Network operations show live output and can be cancelled, leaving the repository usable
- [ ] Credential requests appear in a graphical prompt, tested with a stub askpass program; a cancelled prompt fails cleanly rather than hanging
- [ ] No credentials are stored by the app or shown in command output, including any embedded in a remote's URL
- [ ] Tests use local bare repositories only
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
