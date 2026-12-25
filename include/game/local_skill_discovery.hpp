#pragma once
// Trade skill discoveries (SkillDiscovery.cpp: LoadSkillDiscoveryTable, GetSkillDiscoverySpell), from
// generate_skill_discovery.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <random>

namespace wowee::game {
inline constexpr uint32_t kLocalDiscoverySpells[] = {
#define LOCAL_DISCOVERY_SPELLS
#include "game/local_skill_discovery_generated.inc"
#undef LOCAL_DISCOVERY_SPELLS
};
struct LocalSkillDiscovery { int32_t key; uint32_t spell, reqSkillValue; float chance; };
inline constexpr LocalSkillDiscovery kLocalSkillDiscoveries[] = {
#include "game/local_skill_discovery_generated.inc"
};
/// A spell of MECHANIC_DISCOVERY: crafting it may discover another recipe.
inline bool localDiscoverySpell(uint32_t spell) {
    return std::binary_search(std::begin(kLocalDiscoverySpells), std::end(kLocalDiscoverySpells), spell);
}
/// GetSkillDiscoverySpell: the rows of the spell, else of the skill line; the first row whose roll_chance_f(chance)
/// succeeds with reqSkillValue <= skill and a spell `known` says is not yet known. 0 discovers nothing.
template <class Known, class Rng>
inline uint32_t localSkillDiscoverySpell(uint32_t skillLine, uint32_t spell, uint32_t skill, Known&& known, Rng& rng) {
    const auto rows = [](int32_t key) {
        return std::equal_range(std::begin(kLocalSkillDiscoveries), std::end(kLocalSkillDiscoveries), LocalSkillDiscovery{key, 0, 0, 0},
                                [](const LocalSkillDiscovery& a, const LocalSkillDiscovery& b) { return a.key < b.key; });
    };
    auto range = rows(int32_t(spell));
    if (range.first == range.second) {
        if (!skillLine) return 0;
        range = rows(-int32_t(skillLine));
    }
    for (auto it = range.first; it != range.second; ++it)
        if (std::uniform_real_distribution<float>(0.f, 100.f)(rng) < it->chance && it->reqSkillValue <= skill && !known(it->spell))
            return it->spell;
    return 0;
}
/// 4.1024 GetExplicitDiscoverySpell: among the spell's rows with reqSkillValue <= skill whose spell is not known, a roll
/// over their summed chances picks one; 0 when none is left.
template <class Known, class Rng>
inline uint32_t localExplicitDiscoverySpell(uint32_t spell, uint32_t skill, Known&& known, Rng& rng) {
    const auto range = std::equal_range(std::begin(kLocalSkillDiscoveries), std::end(kLocalSkillDiscoveries), LocalSkillDiscovery{int32_t(spell), 0, 0, 0},
                                        [](const LocalSkillDiscovery& a, const LocalSkillDiscovery& b) { return a.key < b.key; });
    float full = 0;
    for (auto it = range.first; it != range.second; ++it) if (it->reqSkillValue <= skill && !known(it->spell)) full += it->chance;
    float roll = std::uniform_real_distribution<float>(0.f, 100.f)(rng) * full / 100.f;
    for (auto it = range.first; it != range.second; ++it) {
        if (it->reqSkillValue > skill || known(it->spell)) continue;
        if (it->chance > roll) return it->spell;
        roll -= it->chance;
    }
    return 0;
}
/// HasDiscoveredAllSpells: every row of the spell known (or no row).
template <class Known>
inline bool localDiscoveredAll(uint32_t spell, Known&& known) {
    const auto range = std::equal_range(std::begin(kLocalSkillDiscoveries), std::end(kLocalSkillDiscoveries), LocalSkillDiscovery{int32_t(spell), 0, 0, 0},
                                        [](const LocalSkillDiscovery& a, const LocalSkillDiscovery& b) { return a.key < b.key; });
    for (auto it = range.first; it != range.second; ++it) if (!known(it->spell)) return false;
    return true;
}
}
