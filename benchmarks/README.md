# Move generation microbenchmark

This standalone C++23 program measures one T piece on a full-height board.
It separates full move enumeration from finding a path to one target.
It uses SRS+, 180° rotations and spawn row 21 throughout. The pathfinder
has DAS shortcuts enabled.

## Run

From the repository root, choose one backend per build. For example, on
Linux with a C++23 compiler:

```sh
mkdir -p bin
g++ -std=c++23 -O3 -DNDEBUG -Isrc benchmarks/movegen.cpp -o bin/row
g++ -std=c++23 -O3 -DNDEBUG -Isrc -DCOBRA_COL_MAJOR benchmarks/movegen.cpp -o bin/col
./bin/row 9
./bin/col 9
```

In an x64 developer command prompt for MSVC:

```bat
if not exist bin mkdir bin
cl /std:c++latest /EHsc /O2 /DNDEBUG /bigobj /Isrc benchmarks\movegen.cpp /Fo:bin\row.obj /Fe:bin\row.exe
cl /std:c++latest /EHsc /O2 /DNDEBUG /bigobj /Isrc /DCOBRA_COL_MAJOR benchmarks\movegen.cpp /Fo:bin\col.obj /Fe:bin\col.exe
bin\row.exe 9
bin\col.exe 9
```

The optional argument is an odd number of rounds from 1 to 101. The
default is 7. Define `COBRA_BASELINE` to compile the same source against
headers that support only `NONE` and `TSPIN`. Choose the desired header
tree with the include path. Use the same compiler, optimization flags,
backend and processor affinity for comparisons.

## Workloads

- `enumerate` runs the `MoveList` constructor and `popcount()` on 128
  deterministic synthetic boards with varying stack heights, wells and
  holes. Board construction and height calculation are outside the timer.
- `path` uses one reachable aerial target per board, with final rotations
  spread across the four orientations. The result includes hashing the
  returned input sequence.
- `two_corner` requests a Mini in a fixed slot. `miss` requests a Full in
  that same slot, forcing the search to exhaust its reachable states.
  Each workload repeats its one fixture 128 times per pass.

The suffix `_sonic` enables sonic drops. The other rows use one-cell
soft drops. Compare the same workload across revisions to detect a
regression. Different rules can legitimately change the work and outputs.

## Read the CSV

Each round measures four full passes as a batch and takes individual
wall-clock samples in a separate pass. Job order rotates between rounds.
The first two cost columns are medians of the per-call batch averages.
Windows reports thread cycles via `QueryThreadCycleTime`. POSIX builds use
thread CPU nanoseconds. Wall time and the three individual-call percentiles
use nanoseconds. Thread cycles depend on the CPU and its operating conditions.
Wall-time tails include preemption. No I/O occurs inside the timed loops.

A checksum covers the ordered move counts or paths for one pass. Each
subsequent pass must reproduce it. Equal counts alone cannot establish
that two move sets contain identical placements. Run the rule tests as a
separate correctness check. This microbenchmark does not measure perft,
all seven pieces, keyboard playback or end-to-end match performance.
