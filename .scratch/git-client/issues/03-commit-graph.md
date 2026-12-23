# 03: Commit graph and large histories

Status: ready-for-agent
Blocked by: 01
Spec: ../spec.md (user stories 20, 27)

## What to build

The revision grid draws a coloured graph of branches and merges, and stays responsive while a very large history loads.

## Acceptance criteria

- [ ] Linear, branched, merged, octopus-merge and multiple-root histories show correct lanes and connections
- [ ] Each row's accessible description states its lane and parent connections; tests use this rather than pixels
- [ ] Commits stream in topological order, are usable before loading finishes, and are not silently capped
- [ ] Only visible rows are painted
- [ ] An opt-in benchmark generates a 100,000-commit repository and reports time to first rows against the one-second target; the measured result is recorded in this ticket's comments
- [ ] Main-window tests cover the behaviour above, following the spec's testing decisions
