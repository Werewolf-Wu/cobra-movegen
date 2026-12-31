<div align="center">
    <h2>Cobra Movegen</h2>

    A high-performance bitboard-based move generator for tetromino stackers.
</div>

This [fork of Kixenon/cobra-movegen](https://github.com/Kixenon/cobra-movegen)
adds [All-Mini+ and sonic drops](#all-mini-and-sonic-drops) to both board backends.
The C++23 headers work independently of any game engine.

## Overview

This project was originally derived from [Cobra](https://www.youtube.com/@cobra-tetris), but has since gone through major changes, with some reference from [fast-reachability](https://github.com/ImpleLee/fast-reachability/tree/avx512-perft).

Currently, it runs perft from an empty position, though this can be modified as needed in apps/bench.cpp.

## Features

- SRS/SRS+ rotation system
- 180 spins
- T-spin detection (full and mini)
- Configurable piece spawn (rising spawns, clutch clear)
- Full movegen (non-infinite SDF)
- Canonical, deduplicated moves
- Move input pathfinding with finesse
- Column and row-major backends
- SIMD, TMP, and aggressive pruning
- Single-threaded internals, trivially parallelizable
- Header-only library

Benchmarked on an M2 MacBook Pro (results may vary):
```bash
make bench backend=col && ./bin/bench IOLJSZT
Depth: 7 Nodes: 2647076135 Time: 3276ms NPS: 807774224
```

## Usage

- Requires C++23
```bash
make help                 # Shows build information
make bench                # Row-major backend (default)
make bench backend=col    # Column-major backend
./bin/bench <queue (e.g. "IOLJSZT") or "test">
```

If you wish to use this as a submodule, simply include headers in `src`.

Remember to define the rules! More information can be found in `src/ruleset.hpp`
```cpp
struct Rules : RulesetBase {
    static constexpr Policy::KickRule KICKS = Policy::KickRule::SRS;
    static constexpr Policy::SpinRule SPINS = Policy::SpinRule::NONE;
    static constexpr int SPAWN_Y = 19;
    static constexpr bool ENABLE_180 = false;
};
```

## All-Mini+ and sonic drops

The two options work independently. Both apply to `MoveList` and
`PathFinder::get_input`. This example uses the row backend. For the column
backend, replace `row/` with `col/` in both includes. Compile with `-std=c++23 -Isrc`.

```cpp
#include "row/movegen.hpp"
#include "row/pathfinder.hpp"

using namespace Cobra;

struct Rules : RulesetBase {
    static constexpr auto KICKS = Policy::KickRule::SRS_PLUS;
    static constexpr auto SPINS = Policy::SpinRule::ALL_MINI_PLUS;
    static constexpr bool ENABLE_180 = true;
    static constexpr bool SONIC_DROP = true;
    static constexpr int SPAWN_Y = 21;
};

int main() {
    Board<> board{};
    board.set(2, 2);
    board.set(4, 0);
    board.set(5, 1);

    const Move target{Piece::T, Rotation::NORTH, 3, 1, SpinType::MINI};
    const auto path = PathFinder::get_input<Rules, Piece::T>(board, target, true);
    return path.empty() ? 1 : 0;
}
```

The example T has two occupied corners. Its last rotation leaves it unable
to move left, right, up or down, so it earns a Mini.

- **All-Mini+** awards a Mini for four-way immobility after a rotation.
  A T with three occupied corners also qualifies. Two occupied front
  corners or a fin/TST kick upgrade that three-corner T to Full.
  A successful translation clears the spin. A hard drop that moves zero
  rows preserves it. The same cells can have distinct spin outcomes.
- **Sonic drop** makes one `SOFT_DROP` input descend to the first obstruction
  without locking. With `SONIC_DROP` false or omitted, each step descends
  one row. The search models discrete inputs, with no key durations,
  gravity clock or lock delay.

Use the canonical rotation, coordinates and spin from
`MoveList::for_each_move` as the target. Coordinates have their origin at
the bottom left. A successful input path ends in `HARD_DROP`. An empty path
means the spawn or target is unreachable under the selected rules.
The third argument enables DAS shortcuts. Select the piece after Hold
before calling either API.

Either option selects a breadth-first search for move enumeration. It
shares the pathfinder's transitions and can cost more than the default
bitboard generator. The perft numbers above describe the default rules.

The spin semantics follow [Triangle.js](https://github.com/halp1/triangle/blob/27a9000e01367dd6bf539b1906452c76c3a1d9e2/src/engine/index.ts#L1263-L1373)
and its [immobility test](https://github.com/halp1/triangle/blob/27a9000e01367dd6bf539b1906452c76c3a1d9e2/src/engine/utils/tetromino/index.ts).
Spawn height and rotation options remain caller settings.

Run the standalone rule tests from the repository root.

```sh
make test backend=row optimise=no
make test backend=col optimise=no
```

## Links

- [YouTube Channel](https://www.youtube.com/@cobra-tetris)
- [TETR.IO Profile](https://ch.tetr.io/u/cobra)

## Credits

- **Kixenon** - Developer and maintainer
- Special thanks to **ImpleLee** and **Opyu**

## License

This project is open source and available under the Apache 2.0 License.