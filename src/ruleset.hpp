// Modified by Werewolf-Wu for optional spin and soft drop policies.
#pragma once

#include "header.hpp"

#include <concepts>

namespace Cobra {

namespace Policy {

enum class KickRule {
    UNSPECIFIED,
    SRS,
    SRS_PLUS
};

enum class SpinRule {
    NONE,
    TSPIN,
    ALL_MINI_PLUS
};

} // namespace Policy

struct RulesetBase {
    static constexpr Policy::KickRule KICKS = Policy::KickRule::UNSPECIFIED;
    static constexpr Policy::SpinRule SPINS = Policy::SpinRule::NONE;
    static constexpr int SPAWN_Y = -1;
    static constexpr bool ENABLE_180 = false;
    static constexpr bool SONIC_DROP = false;
};

template <typename R>
concept Ruleset = requires {
    { R::KICKS } -> std::convertible_to<Policy::KickRule>;
    { R::SPINS } -> std::convertible_to<Policy::SpinRule>;
    { R::SPAWN_Y } -> std::convertible_to<int>;
    { R::ENABLE_180 } -> std::convertible_to<bool>;
} && (R::KICKS != Policy::KickRule::UNSPECIFIED)
  && (R::SPAWN_Y >= 0 && R::SPAWN_Y < ROW_NB);

// Existing structural rulesets need not inherit RulesetBase.
namespace Policy {

template <Ruleset R>
constexpr bool sonic_drop = [] {
    if constexpr (requires { R::SONIC_DROP; })
        return R::SONIC_DROP;
    return false;
}();

template <Ruleset R, Piece p>
constexpr bool tracks_spin = R::SPINS == SpinRule::ALL_MINI_PLUS ||
    (p == Piece::T && R::SPINS == SpinRule::TSPIN);

} // namespace Policy

} // namespace Cobra
