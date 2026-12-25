#pragma once
// Loot::generateMoneyLoot of a creature's mingold..maxgold, from generate_creature_gold.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <random>
namespace wowee::game {
struct LocalCreatureGold { uint32_t entry, minGold, maxGold; };
inline constexpr LocalCreatureGold kLocalCreatureGold[] = {
#include "game/local_creature_gold_generated.inc"
};
/// The corpse's money: the catalog's amount for a creature whose range is empty, else
/// urand(min, max) below a 32700 copper span and urand(min >> 8, max >> 8) << 8 above it.
template<class Rng>
inline uint32_t localRollCreatureGold(uint32_t entry, uint32_t catalogMoney, Rng& rng) {
    if (!catalogMoney) return 0;
    const auto it = std::lower_bound(std::begin(kLocalCreatureGold), std::end(kLocalCreatureGold), entry,
        [](const LocalCreatureGold& r, uint32_t e) { return r.entry < e; });
    if (it == std::end(kLocalCreatureGold) || it->entry != entry) return catalogMoney;
    if (it->maxGold - it->minGold < 32700u) return std::uniform_int_distribution<uint32_t>(it->minGold, it->maxGold)(rng);
    return std::uniform_int_distribution<uint32_t>(it->minGold >> 8, it->maxGold >> 8)(rng) << 8;
}
}
