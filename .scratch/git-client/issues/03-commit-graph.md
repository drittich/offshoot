# 03: Commit graph and large histories

Status: resolved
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
- Ticket 05's slower figures (all rows after 1.16 s, longest frame 100 ms) came from the kind of build, not from the code. The figures above match an optimised build (`RelWithDebInfo`); ticket 05's match the default Debug build. Built alike and run in turn, ticket 03's code (d568e3e) and ticket 05's (2b92f81) perform the same, so there was nothing to fix. Load average 5 to 8, 6 or more runs each:

  | Build | Commit | First rows | All rows | Longest frame |
  | --- | --- | --- | --- | --- |
  | Debug | d568e3e | 435–484 ms | 1010–1190 ms | 84–94 ms |
  | Debug | 2b92f81 | 462–655 ms | 1044–1522 ms | 87–105 ms |
  | RelWithDebInfo | d568e3e | 447–462 ms | 730–760 ms | 32–41 ms |
  | RelWithDebInfo | 2b92f81 | 458–511 ms | 735–829 ms | 31–40 ms |

  The benchmark now prints which kind of build it is.
- Ticket 10's features don't make loading slower. Medians of 24 optimised runs each, in random order, load average about 11: 498 ms, 808 ms and 38.5 ms before; 485 ms, 797 ms and 36 ms after.
