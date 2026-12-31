// Modified by Werewolf-Wu for shared lock enumeration and input paths.
#pragma once

#include "header.hpp"
#include "gen.hpp"
#include "ruleset.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace Cobra {

namespace PathFinder {

enum class Input : uint8_t {
    NO_INPUT, SHIFT_LEFT, SHIFT_RIGHT, DAS_LEFT, DAS_RIGHT, ROTATE_CW, ROTATE_CCW, ROTATE_FLIP, SOFT_DROP, HARD_DROP
};

using Inputs = std::vector<Input>;

namespace detail {

// The same graph drives move enumeration and path reconstruction. The
// enumeration pass needs no parent links and visits every reachable lock.
template <Ruleset RulesT, Piece p, bool trace, typename BoardT, typename Visit>
Inputs search(const BoardT& b, const bool useFinesse, const int force, Visit&& visit) {
    static_assert(p.is_ok());
    static_assert(BoardT::H == ROW_NB);
    constexpr bool allMini = RulesT::SPINS == Policy::SpinRule::ALL_MINI_PLUS;
    constexpr bool checkSpin = Policy::tracks_spin<RulesT, p>;
    constexpr auto spinMul = checkSpin ? SpinType::size : 1;
    constexpr int SPAWN_Y = RulesT::SPAWN_Y;
    constexpr auto cSize = Gen::canonical_size<p>();
    constexpr auto sSize = Gen::search_size<p>();

    const Gen::SmearedBoard<BoardT, cSize> usable = Gen::usable_map<BoardT, p>(b);

    assert(force >= 0);
    const int threshold = SPAWN_Y + 1 + std::min(force, BoardT::H - SPAWN_Y - 1);
    const int spawn = [&] {
        int s = SPAWN_Y;
        for (; s < threshold && !usable[Rotation::NORTH].get(Gen::SPAWN_X, s); ++s);
        return s;
    }();

    if (spawn == threshold)
        return {};

    struct PathNode {
        Input input;
        uint16_t prev;
    };
    struct GhostMove {
        Rotation r;
        SpinType s;
        int8_t x;
        int8_t y;
        uint16_t prev;

        GhostMove(Rotation rotation, int col, int row, uint16_t parent, SpinType spin) :
            r(rotation), s(spin), x(static_cast<int8_t>(col)), y(static_cast<int8_t>(row)), prev(parent) {}

        static constexpr uint16_t root() { return std::numeric_limits<uint16_t>::max(); }
    };

    // At one pose, a slide and a final rotation can produce distinct locks.
    std::array<Gen::SmearedBoard<BoardT, sSize>, spinMul> searched{};
    std::vector<GhostMove> queue;
    queue.reserve(128);
    size_t head = 0;
    std::vector<PathNode> internal;
    if constexpr (trace)
        internal.reserve(256);

    queue.emplace_back(Rotation::NORTH, Gen::SPAWN_X, spawn, GhostMove::root(), SpinType::NONE);
    searched[SpinType::NONE][Rotation::NORTH].set(Gen::SPAWN_X, spawn);

    while (head < queue.size()) {
        GhostMove m = queue[head++];
        // At half capacity we move at most as many entries as we consumed.
        if (2 * head >= queue.capacity()) {
            queue.erase(queue.begin(), queue.begin() + static_cast<std::ptrdiff_t>(head));
            head = 0;
        }

        auto update = [&]<Input input>(const GhostMove& l) {
            assert(is_ok_x(l.x));
            assert(is_ok_y(l.y));

            auto& entry = searched[l.s][l.r];

            if (!entry.get(l.x, l.y)) {
                entry.set(l.x, l.y);
                auto index = GhostMove::root();
                if constexpr (trace) {
                    index = static_cast<uint16_t>(internal.size());
                    internal.push_back({input, l.prev});
                }
                queue.emplace_back(l.r, l.x, l.y, index, l.s);
            }
        };

        const auto orientation = Gen::canonical_r<p>(m.r);
        int dropY = m.y;
        while (dropY > 0 && usable[orientation].get(m.x, dropY - 1)) {
            --dropY;
            if constexpr (!trace && !Policy::sonic_drop<RulesT>)
                break;
        }

        if constexpr (trace) {
            // A zero-distance hard drop retains the last rotation.
            const SpinType spin = dropY == m.y ? m.s : SpinType(SpinType::NONE);
            if (visit(orientation, m.x, dropY, spin)) {
                Inputs result;
                for (uint16_t i = m.prev; i != GhostMove::root(); i = internal[i].prev)
                    result.push_back(internal[i].input);
                std::ranges::reverse(result);
                result.push_back(Input::HARD_DROP);
                return result;
            }
        } else if (dropY == m.y) {
            // Soft drops reach every projected lock and clear the spin on descent.
            visit(orientation, m.x, m.y, m.s);
        }

        m.s = SpinType::NONE;

        if constexpr (p != Piece::O) {
            constexpr size_t kickIndex = Gen::kick_index<RulesT, p>();
            constexpr size_t kick180Index = Gen::kick180_index<p>();

            m.r.route([&]<Rotation r>{
                auto rotate = [&]<Gen::Direction d, const auto& kickTable>{
                    constexpr Input input = []{
                        switch (d) {
                            case Gen::Direction::CW: return Input::ROTATE_CW;
                            case Gen::Direction::CCW: return Input::ROTATE_CCW;
                            case Gen::Direction::FLIP: return Input::ROTATE_FLIP;
                            default: std::unreachable();
                        }
                    }();
                    constexpr Rotation r1 = Gen::rotate<d>(r);
                    constexpr Rotation r1c = Gen::canonical_r<p>(r1);
                    constexpr auto off = Gen::canonical_offset<p>(r) - Gen::canonical_offset<p>(r1);
                    constexpr size_t kickSize = Gen::kick_size<RulesT, d, kickTable[r].size()>();

                    GhostMove l = m;
                    l.r = r1;

                    const auto obstructed = [&](const int x, const int y) {
                        return !is_ok_x(x) || !is_ok_y(y) || b.get(x, y);
                    };

                    [&]<size_t... i>(std::index_sequence<i...>) {
                        ([&]{
                            if constexpr (Gen::kick_is_dominated<p, r, d, kickTable, i>())
                                return true;

                            constexpr auto kick = kickTable[r][i] + off;
                            l.x = m.x + kick.x;
                            l.y = m.y + kick.y;

                            if (!is_ok_x(l.x) || !is_ok_y(l.y) || !usable[r1c].get(l.x, l.y))
                                return true;

                            if constexpr (checkSpin && p == Piece::T) {
                                const std::array corner = {
                                    obstructed(l.x - 1, l.y + 1),
                                    obstructed(l.x + 1, l.y + 1),
                                    obstructed(l.x + 1, l.y - 1),
                                    obstructed(l.x - 1, l.y - 1)
                                };
                                if (corner[0] + corner[1] + corner[2] + corner[3] >= 3) {
                                    const bool front = corner[r1] && corner[Gen::rotate<Gen::Direction::CW>(r1)];
                                    // Only downward fin/TST kicks upgrade an All-Mini+ T.
                                    constexpr bool fin = (r == Rotation::NORTH || r == Rotation::SOUTH) &&
                                        ((r1 == Rotation::WEST && kick == Coordinates(1, -2)) ||
                                         (r1 == Rotation::EAST && kick == Coordinates(-1, -2)));
                                    l.s = (front || (allMini ? fin : i >= 4)) ? SpinType::FULL : SpinType::MINI;
                                }
                            }

                            if constexpr (allMini) {
                                const auto fits = [&](int x, int y) {
                                    return is_ok_x(x) && is_ok_y(y) && usable[r1c].get(x, y);
                                };
                                if (l.s == SpinType::NONE &&
                                    !fits(l.x, l.y - 1) && !fits(l.x, l.y + 1) &&
                                    !fits(l.x - 1, l.y) && !fits(l.x + 1, l.y))
                                    l.s = SpinType::MINI;
                            }

                            update.template operator()<input>(l);
                            return false;
                        }() && ...);
                    }(std::make_index_sequence<kickSize>());
                };
                rotate.template operator()<Gen::Direction::CW, Gen::kicks[kickIndex][Gen::Direction::CW]>();
                rotate.template operator()<Gen::Direction::CCW, Gen::kicks[kickIndex][Gen::Direction::CCW]>();
                if constexpr (RulesT::ENABLE_180)
                    rotate.template operator()<Gen::Direction::FLIP, Gen::kicks180[kick180Index]>();

            });
        }

        {
            auto shift = [&]<int dx, Input input>{
                static_assert(dx == 1 || dx == -1);
                GhostMove l = m;
                l.x += dx;

                if (is_ok_x(l.x) && usable[Gen::canonical_r<p>(l.r)].get(l.x, l.y)) {
                    update.template operator()<input>(l);

                    if (useFinesse) { // DAS
                        const int x = l.x;
                        while (is_ok_x(l.x + dx) && usable[Gen::canonical_r<p>(l.r)].get(l.x + dx, l.y))
                            l.x += dx;

                        if (l.x != x)
                            update.template operator()<dx == 1 ? Input::DAS_RIGHT : Input::DAS_LEFT>(l);
                    }
                }
            };
            shift.template operator()<-1, Input::SHIFT_LEFT>();
            shift.template operator()<1, Input::SHIFT_RIGHT>();
        }

        if (dropY < m.y) {
            GhostMove l = m;
            l.y = static_cast<int8_t>(Policy::sonic_drop<RulesT> ? dropY : m.y - 1);
            update.template operator()<Input::SOFT_DROP>(l);
        }
    }

    return {};
}

template <Ruleset RulesT>
constexpr bool enumerate_by_path = RulesT::SPINS == Policy::SpinRule::ALL_MINI_PLUS ||
    Policy::sonic_drop<RulesT>;

template <Ruleset RulesT, Piece p, typename BoardT, typename Moves>
void enumerate(const BoardT& b, int force, Moves& moves) {
    // Compact boards can omit the empty rows around spawn.
    const auto full = b.template cast_height<ROW_NB>();
    search<RulesT, p, false>(full, false, force,
        [&](Rotation r, int x, int y, SpinType s) {
            if (y < BoardT::H)
                moves[s][r].set(x, y);
            return false;
        });
}

} // namespace detail

} // namespace PathFinder

} // namespace Cobra
