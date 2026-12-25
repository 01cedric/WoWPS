#pragma once
// creature melee damage range and swing time (Creature::SelectLevel, Creature::CalculateMinMaxDamage,
// BaseAttackTime), from generate_creature_melee.py.
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace wowee::game {
struct LocalCreatureMeleeEntry { uint32_t entry, baseAttackTime, unitClass, expansion; float baseVariance, damageModifier; };
struct LocalCreatureClassLevel { uint32_t unitClass, level; float damage[3]; uint32_t attackPower; };
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_CREATURE_MELEE)
extern const LocalCreatureMeleeEntry kLocalCreatureMeleeEntries[29947];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalCreatureMeleeEntry kLocalCreatureMeleeEntries[] = {
#else
inline constexpr LocalCreatureMeleeEntry kLocalCreatureMeleeEntries[] = {
#endif
#define LOCAL_CREATURE_MELEE_ENTRIES
#include "game/local_creature_melee_generated.inc"
#undef LOCAL_CREATURE_MELEE_ENTRIES
};
static_assert(sizeof(kLocalCreatureMeleeEntries) / sizeof(kLocalCreatureMeleeEntries[0]) == 29947);
#endif
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_CREATURE_MELEE)
extern const LocalCreatureClassLevel kLocalCreatureClassLevels[400];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalCreatureClassLevel kLocalCreatureClassLevels[] = {
#else
inline constexpr LocalCreatureClassLevel kLocalCreatureClassLevels[] = {
#endif
#include "game/local_creature_melee_generated.inc"
};
static_assert(sizeof(kLocalCreatureClassLevels) / sizeof(kLocalCreatureClassLevels[0]) == 400);
#endif
inline const LocalCreatureMeleeEntry* localCreatureMeleeEntry(uint32_t entry) {
    const auto* it = std::lower_bound(std::begin(kLocalCreatureMeleeEntries), std::end(kLocalCreatureMeleeEntries), entry,
                                      [](const LocalCreatureMeleeEntry& e, uint32_t k) { return e.entry < k; });
    return it != std::end(kLocalCreatureMeleeEntries) && it->entry == entry ? it : nullptr;
}
/// BaseAttackTime in seconds (2 s when the template has none).
inline float localCreatureAttackSeconds(uint32_t entry) {
    const auto* e = localCreatureMeleeEntry(entry);
    return e && e->baseAttackTime >= 100 && e->baseAttackTime <= 10000 ? float(e->baseAttackTime) / 1000.f : 2.f;
}
/// The main hand's minimum and maximum at `level`: ((BaseDamage[exp] (x1.5 for the maximum) + AP / 14 x BaseVariance)
/// x DamageModifier x BaseAttackTime / 1000). False when the template or its class level is unknown.
inline bool localCreatureMeleeRange(uint32_t entry, uint32_t level, float& low, float& high) {
    const auto* e = localCreatureMeleeEntry(entry);
    if (!e) return false;
    const uint32_t unitClass = e->unitClass ? e->unitClass : 1;
    const auto* row = std::find_if(std::begin(kLocalCreatureClassLevels), std::end(kLocalCreatureClassLevels),
                                   [&](const LocalCreatureClassLevel& r) { return r.unitClass == unitClass && r.level == level; });
    if (row == std::end(kLocalCreatureClassLevels)) return false;
    const float base = row->damage[std::min<uint32_t>(e->expansion, 2)];
    const float apPart = float(row->attackPower) / 14.f * e->baseVariance;
    const float speed = localCreatureAttackSeconds(entry);
    low = std::max(0.f, (base + apPart) * e->damageModifier * speed);
    high = std::max(low, (base * 1.5f + apPart) * e->damageModifier * speed);
    return true;
}
}
