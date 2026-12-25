#pragma once
// creature_classlevelstats.basehp2 (CLASS_WARRIOR, levels 1-100) at the
// pinned AzerothCore data: CreatureBaseStats::BaseHealth[EXPANSION_WRATH_OF_THE_LICH_KING],
// which AuraEffect::CalculateAmount divides by 4.75 for the damage a breakable
// crowd control absorbs (SpellAuraEffects.cpp:491-520). Generated from
// data/sql/base/db_world/creature_classlevelstats.sql; a zero there loads as 1.
#include <cstdint>
namespace wowee::game {
inline constexpr uint32_t kLocalWarriorBaseHealthWrath[100] = {
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,5228,5398,5568,5742,1,1,
    1,1,1,1,1,1,1,6986,7984,8982,9291,9610,9940,10282,10635,11001,11379,11770,12175,12600,
    13033,13481,13945,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
};
/// The damage a caster's breakable control takes before it breaks:
/// int32(BaseHealth / 4.75f).
inline uint32_t localBreakableControlDamage(uint32_t casterLevel, int32_t glyphPct = 0) {
    const uint32_t level = casterLevel < 1 ? 1 : casterLevel > 100 ? 100 : casterLevel;
    const float amount = float(kLocalWarriorBaseHealthWrath[level - 1]) / 4.75f;
    // AddPct of the caster's OVERRIDE_CLASS_SCRIPTS 7801 glyph (Glyph of Fear,
    // Frost Nova, Entangling Roots, Hex).
    return uint32_t(amount + amount * float(glyphPct) / 100.f);
}
}
