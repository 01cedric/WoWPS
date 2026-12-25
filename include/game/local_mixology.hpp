#pragma once
// Mixology's battle and guardian elixirs, from generate_mixology.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalMixology { uint32_t spell, bonusTenths, recipe; };
inline constexpr LocalMixology kLocalMixology[] = {
#include "game/local_mixology_generated.inc"
};
inline constexpr uint32_t kLocalMixologySpell = 53042;
inline const LocalMixology* localMixology(uint32_t spell) {
    const auto it = std::lower_bound(std::begin(kLocalMixology), std::end(kLocalMixology), spell,
        [](const LocalMixology& r, uint32_t s) { return r.spell < s; });
    return it != std::end(kLocalMixology) && it->spell == spell ? &*it : nullptr;
}
}
