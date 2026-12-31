// Modified by Werewolf-Wu for shared input search.
#pragma once

#include "board.hpp"
#include "../path_search.hpp"

namespace Cobra::PathFinder {

template <Ruleset RulesT, Piece p>
Inputs get_input(const Board<>& b, const Move& target, const bool useFinesse, const int force = 0) {
    if constexpr (!Policy::tracks_spin<RulesT, p>)
        assert(target.spin == SpinType::NONE);

    return detail::search<RulesT, p, true>(b, useFinesse, force,
        [&](Rotation r, int x, int y, SpinType s) {
            return r == target.rotation && x == target.x && y == target.y && s == target.spin;
        });
}

} // namespace Cobra::PathFinder
