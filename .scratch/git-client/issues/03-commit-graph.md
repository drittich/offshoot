# 03: Commit graph and large histories

Status: ready-for-agent
Blocked by: 01
Spec: ../spec.md (user stories 20, 27)

## What to build

The revision grid draws a coloured graph of branches and merges, and stays responsive while a very large history loads.

## Acceptance criteria

- [x] Linear, branched, merged, octopus-merge and multiple-root histories show correct lanes and connections
- [x] Each row's accessible description states its lane and parent connections; tests use this rather than pixels
- [x] Commits stream in topological order, are usable before loading finishes, and are not silently capped
- [x] Only visible rows are painted
- [x] An opt-in benchmark generates a 100,000-commit repository and reports time to first rows against the one-second target; the measured result is recorded in this ticket's comments
- [x] Main-window tests cover the behaviour above, following the spec's testing decisions

## Comments

- Benchmark (`cmake --build build --target benchmark`), 100,000 commits with regular merges, warm cache, no commit-graph file, offscreen: first rows after 486, 467 and 472 ms, against the 1,000 ms target. All rows after 797, 759 and 781 ms. While scrolling during loading, frames were 16 ms apart in the middle and 39 ms at worst. The load average was 10.9 on 24 threads, from other work. Git itself takes about 0.4 s before its first row, because topological order makes it read the whole history first.
- A row's description reads "Lane 2. Parent 1a2b3c4 in lane 1, through lane 2. Passing: lane 1." "Through" is the lane the line leaves by, given when it differs from the parent's. "Passing" lists the other lines.
- Commits waiting for the same parent share the leftmost of their lanes, which keeps the graph narrow.
- The graph column fits the visible rows, up to a third of the grid's width. Lanes beyond that are cut off.
- For ticket 11: `GraphLayout::finish()` marks parents that never appeared as omitted. They get a dotted stub and "is not shown" instead of a line. No main-window test can reach this until filters exist; it was checked with a throwaway program on random histories, so ticket 11 should add the tests. Until `finish()`, each missing parent holds a lane, so a filtered history that is large should be laid out only once it has loaded.
