#ifdef COBRA_COL_MAJOR
#include "../src/col/movegen.hpp"
#include "../src/col/pathfinder.hpp"
#else
#include "../src/row/movegen.hpp"
#include "../src/row/pathfinder.hpp"
#endif

#include <array>
#include <bit>
#include <cstdlib>
#include <iostream>

namespace {
using namespace Cobra;

struct Rules : RulesetBase {
    static constexpr auto KICKS = Policy::KickRule::SRS_PLUS;
    static constexpr auto SPINS = Policy::SpinRule::ALL_MINI_PLUS;
    static constexpr int SPAWN_Y = 21;
    static constexpr bool ENABLE_180 = true;
    static constexpr bool SONIC_DROP = true;
};

struct Step : Rules {
    static constexpr bool SONIC_DROP = false;
};

struct Corners : Rules {
    static constexpr auto SPINS = Policy::SpinRule::TSPIN;
};

// Bit y in column x marks the cell (x, y).
Board<> board(const std::array<unsigned, COL_NB>& columns) {
    Board<> b{};
    for (int x = 0; x < COL_NB; ++x)
        for (unsigned bits = columns[static_cast<size_t>(x)]; bits; bits &= bits - 1)
            b.set(x, std::countr_zero(bits));
    return b;
}

void check(bool ok, const char* name) {
    if (!ok) {
        std::cerr << "Failed: " << name << '\n';
        std::exit(EXIT_FAILURE);
    }
}

template <Piece p, typename R = Rules>
void expect(const char* name, const Board<>& b, Rotation r, int x, int y, SpinType spin,
            bool reachable = true, int force = 0) {
    const Move target{p, r, x, y, spin};
    const MoveList<R, p, Board<>> moves(b, b.max_y(), force);
    int count = 0, matches = 0;
    moves.for_each_move([&]<Rotation rot>(int mx, int my, SpinType s) {
        ++count;
        if (rot == r && mx == x && my == y && s == spin)
            ++matches;
    });
    check(count == moves.popcount() && matches == int(reachable), name);
    for (bool finesse : {false, true}) {
        const auto inputs = PathFinder::get_input<R, p>(b, target, finesse, force);
        check(!inputs.empty() == reachable, name);
        if (reachable)
            check(inputs.back() == PathFinder::Input::HARD_DROP, name);
    }
}

void test() {
    // The T touches two occupied corners and cannot translate in any direction.
    const auto slot = board({0, 0, 4, 0, 1, 2});
    expect<Piece::T>("two-corner mini", slot, Rotation::NORTH, 3, 1, SpinType::MINI);
    expect<Piece::T, Step>("step drop into mini", slot, Rotation::NORTH, 3, 1, SpinType::MINI);
    expect<Piece::T, Corners>("corner-only T", slot, Rotation::NORTH, 3, 1, SpinType::MINI, false);
    expect<Piece::T>("two corners cannot score full", slot, Rotation::NORTH, 3, 1, SpinType::FULL, false);
    expect<Piece::T>("fin kick", board({0, 0, 0, 0, 0, 5, 16, 17, 0, 4}),
                     Rotation::EAST, 6, 1, SpinType::FULL);
    const auto wall = board({0, 0, 0, 0, 0, 0, 0, 0, 6, 3});
    expect<Piece::T>("wall mini", wall, Rotation::WEST, 9, 3, SpinType::MINI);
    expect<Piece::T>("same cells without spin", wall, Rotation::WEST, 9, 3, SpinType::NONE);
    expect<Piece::T, Step>("step wall mini", wall, Rotation::WEST, 9, 3, SpinType::MINI);
    expect<Piece::T, Step>("step wall without spin", wall, Rotation::WEST, 9, 3, SpinType::NONE);
    expect<Piece::I>("I spin", board({0, 0, 0, 0, 0, 3, 6}), Rotation::NORTH, 7, 0, SpinType::MINI);
    expect<Piece::J>("J spin", board({0, 0, 2, 7}), Rotation::NORTH, 1, 0, SpinType::MINI);
    expect<Piece::L>("L spin", board({0, 0, 0, 0, 0, 2, 3, 2}), Rotation::NORTH, 8, 0, SpinType::MINI);
    expect<Piece::S>("S spin", board({0, 0, 0, 0, 0, 2, 15, 13}), Rotation::NORTH, 8, 1, SpinType::MINI);
    expect<Piece::Z>("Z spin", board({0, 0, 2, 2, 3}), Rotation::NORTH, 1, 0, SpinType::MINI);
    expect<Piece::T>("mobile T", {}, Rotation::NORTH, 4, 0, SpinType::MINI, false);
    expect<Piece::I>("vertical drop", {}, Rotation::EAST, 5, 2, SpinType::NONE);

    // The O has to slide left at y=1. A sonic drop reaches y=0 outside the slot.
    const auto shelf = board({9});
    expect<Piece::O, Step>("step drop", shelf, Rotation::NORTH, 0, 1, SpinType::NONE);
    expect<Piece::O>("sonic drop", shelf, Rotation::NORTH, 0, 1, SpinType::NONE, false);

    // A direct hard drop still takes one input even with one-row soft drops.
    const Move straight{Piece::T, Rotation::NORTH, 4, 0, SpinType::NONE};
    check(PathFinder::get_input<Step, Piece::T>({}, straight, true) ==
          PathFinder::Inputs{PathFinder::Input::HARD_DROP}, "direct hard drop");

    const auto blocked = board({0, 0, 0, 0, 1u << 21});
    expect<Piece::O>("blocked spawn", blocked, Rotation::NORTH, 4, 22, SpinType::NONE, false);
    expect<Piece::O>("raised spawn", blocked, Rotation::NORTH, 4, 22, SpinType::NONE, true, 1);

    constexpr int h = BoardBase::Y[0];
    const Board<h> compact{};
    check(MoveList<Rules, Piece::T, Board<h>>(compact, 0).popcount() == 34, "compact board");
}
} // namespace

int main() {
    test();
    std::cout << "Rules tests passed\n";
}
