#pragma once
// the shaman's totems (AzerothCore 4e80596, Entities/Totem/Totem.cpp,
// Spells/SpellEffects.cpp Spell::EffectSummonType's SUMMON_TYPE_TOTEM arm):
// the reference's own tables - a totem creature's spells
// (creature_template_spell, Totem::GetSpell(slot)) and the display per owner
// race and slot (player_totem_model, ObjectMgr::GetModelForTotem) - and the
// placement of a summoned totem.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <utility>

namespace wowee::game {

struct LocalTotemCreature { uint32_t entry = 0, spell0 = 0, spell1 = 0; const char* name = ""; };
inline constexpr LocalTotemCreature kLocalTotemCreatures[] = {
#include "game/local_totem_creatures_generated.inc"
};
/// A CREATURE_TYPE_TOTEM row of creature_template with its creature spells.
inline const LocalTotemCreature* localTotemCreature(uint32_t entry) {
    const auto it = std::lower_bound(std::begin(kLocalTotemCreatures), std::end(kLocalTotemCreatures), entry,
        [](const LocalTotemCreature& c, uint32_t e) { return c.entry < e; });
    return it != std::end(kLocalTotemCreatures) && it->entry == entry ? &*it : nullptr;
}

struct LocalTotemModel { uint8_t slot = 0, race = 0; uint32_t display = 0; };
inline constexpr LocalTotemModel kLocalTotemModels[] = {
#include "game/local_totem_models_generated.inc"
};
/// ObjectMgr::GetModelForTotem(slot, race): the row's display, 0 without one
/// (Totem::InitStats then sets display 0).
inline uint32_t localTotemModel(uint8_t slot, uint8_t race) {
    for (const auto& m : kLocalTotemModels) if (m.slot == slot && m.race == race) return m.display;
    return 0;
}

/// SUMMON_SLOT_TOTEM_FIRE .. SUMMON_SLOT_TOTEM_AIR (SharedDefines.h:3542-3555).
inline constexpr uint8_t kLocalTotemSlots = 4;
/// Spell::SelectImplicitCasterDestTargets' totem arm (Spell.cpp:1689-1728):
/// TARGET_DEST_CASTER_FRONT_RIGHT (41) -pi/4, BACK_RIGHT (42) -3pi/4,
/// BACK_LEFT (43) +3pi/4, FRONT_LEFT (44) +pi/4 (SpellInfo.cpp:95-120) from the
/// caster's facing.
inline bool localTotemTarget(uint32_t target) { return target >= 41 && target <= 44; }
inline float localTotemTargetAngle(uint32_t target) {
    constexpr float pi = 3.14159265358979323846f;
    switch (target) {
    case 41: return -pi / 4.f;
    case 42: return -3.f * pi / 4.f;
    case 43: return 3.f * pi / 4.f;
    case 44: return pi / 4.f;
    default: return 0.f;
    }
}
/// "DefaultTotemDistance": 3.0 yd when the effect has no radius, raised to the
/// caster's combat reach when that is larger (Spell.cpp:1704-1721).
inline constexpr float kLocalTotemDistance = 3.0f;
/// 3.83 Totemic Recall's refund, cast by Spell::EffectDestroyAllTotems with
/// the amount as its base points (SPELL_EFFECT_ENERGIZE, POWER_MANA).
inline constexpr uint32_t kLocalTotemicRecallEnergizeSpell = 39104;
/// 3.86 AuraEffect::CalculatePeriodic's m_periodicTimer of a totem's
/// SPELL_ATTR5_EXTRA_INITIAL_PERIOD aura: "make it ALMOST instant".
inline constexpr int64_t kLocalTotemInitialPulseMs = 100;
/// A bound on the ticks one update may owe a pulse totem (an update longer
/// than this many amplitudes is a stall, not play).
inline constexpr unsigned kLocalMaxTotemPulsesPerUpdate = 16;
/// 3.87 spell_sha_healing_stream_totem (spell_script_names): the dummies of
/// Healing Stream Totem 1-9, whose OnEffectHitTarget casts 52042 with the
/// computed heal, and Glyph of Healing Stream Totem's aura.
inline constexpr uint32_t kLocalHealingStreamPulseSpells[] = {52041, 52046, 52047, 52048, 52049, 52050, 58759, 58760, 58761};
inline constexpr uint32_t kLocalHealingStreamHealSpell = 52042;
inline constexpr uint32_t kLocalGlyphOfHealingStreamTotem = 55456;
/// 4.109 SPELL_SHAMAN_STONECLAW_TOTEM (spell_shaman.cpp:61): the absorb
/// spell_sha_stoneclaw_totem casts, and SPELL_SHAMAN_GLYPH_OF_STONECLAW_TOTEM.
inline constexpr uint32_t kLocalStoneclawAbsorbSpell = 55277, kLocalStoneclawGlyphSpell = 63298;
/// 4.112 NPC_EARTH_ELEMENTAL (PetDefines.h) and SPELL_SHAMAN_ANGEREDEARTH (pet_shaman.cpp).
inline constexpr uint32_t kLocalGreaterEarthElementalEntry = 15352, kLocalAngeredEarthSpell = 36213;
/// 4.113 NPC_FIRE_ELEMENTAL and npc_pet_shaman_fire_elemental's spells: Fire
/// Blast, Fire Nova and Fire Shield (13377, a spell_dbc row absent from the
/// client data: PERIODIC_TRIGGER_SPELL of 13376 every 3000 ms on itself), with
/// their spell_bonus_data coefficients (Pet Shaman - Fire Elemental ...).
inline constexpr uint32_t kLocalGreaterFireElementalEntry = 15438, kLocalFireElementalBlastSpell = 57984,
    kLocalFireElementalNovaSpell = 12470, kLocalFireElementalShieldSpell = 13376, kLocalFireElementalShieldIntervalMs = 3000;
inline constexpr float kLocalFireElementalBlastCoefficient = 0.2f, kLocalFireElementalNovaCoefficient = 0.5f,
    kLocalFireElementalShieldCoefficient = 0.015f;
inline bool localHealingStreamPulse(uint32_t id) {
    for (const auto s : kLocalHealingStreamPulseSpells) if (s == id) return true;
    return false;
}
/// 3.89 spell_sha_cleansing_totem_pulse (spell_script_names): Cleansing
/// Totem's dummy, whose OnEffectHitTarget casts 52025 (one poison, one
/// disease) at the unit it hit, the totem the original caster.
inline constexpr uint32_t kLocalCleansingTotemPulseSpell = 8171;
/// 4.337 spell_sha_mana_tide (16191: the periodic tick casts its trigger with
/// the aura's amount as base points) and spell_sha_mana_tide_totem (39610:
/// OnEffectHitTarget energizes each mana user that percentage of its maximum
/// mana through 39609, plus Glyph of Mana Tide's amount, 55441 effect 0: 1).
inline constexpr uint32_t kLocalManaTidePulseSpell = 39610, kLocalManaTideEnergizeSpell = 39609, kLocalGlyphOfManaTide = 55441;
inline constexpr uint32_t kLocalGlyphOfManaTideAmount = 1;
inline constexpr uint32_t kLocalCleansingTotemEffectSpell = 52025;
/// 3.93 spell_sha_fire_nova (-1535): the DUMMY at the caster has the caster
/// cast the same rank of 8349 at its fire totem (Unit::m_SummonSlot[1]);
/// spell_ranks pairs the two chains rank by rank.
inline constexpr uint32_t kLocalFireNovaSpells[] = {1535, 8498, 8499, 11314, 11315, 25546, 25547, 61649, 61657};
inline constexpr uint32_t kLocalFireNovaChildren[] = {8349, 8502, 8503, 11306, 11307, 25535, 25537, 61650, 61654};
inline uint32_t localFireNovaChild(uint32_t id) {
    for (size_t i = 0; i < std::size(kLocalFireNovaSpells); ++i) if (kLocalFireNovaSpells[i] == id) return kLocalFireNovaChildren[i];
    return 0;
}
/// DEFAULT_WORLD_OBJECT_SIZE (ObjectDefines.h:44): a totem display whose
/// creature_model_info has no CombatReach.
inline constexpr float kLocalTotemDefaultReach = 0.389f;
/// creature_model_info CombatReach of the race totem models: 1.0 for the
/// Tauren (4587, 4588, 4590) and Draenei (19071, 19073-19075) ones, the
/// default for the rest (4589 and the Orc, Dwarf and Troll 307xx models).
inline float localTotemCombatReach(uint32_t display) {
    switch (display) {
    case 4587: case 4588: case 4590: case 19071: case 19073: case 19074: case 19075: return 1.0f;
    default: return kLocalTotemDefaultReach;
    }
}

/// SpellEffectInfo::CalcValue's level arm for a decoded totem-health interval.
/// The DieSides roll was normalized to inclusive low/high values by the
/// importer. Both ends receive the same level term; the caller chooses one
/// value with an inclusive uniform roll and then applies spell modifiers.
inline std::pair<int32_t,int32_t> localTotemHealthRangeAtLevel(
    uint8_t ownerLevel,uint32_t baseLevel,uint16_t spellLevel,uint32_t maxLevel,
    int32_t low,int32_t high,float perLevel) {
    double levelTerm=0;
    if(perLevel!=0.f) {
        int64_t level=ownerLevel;
        if(maxLevel&&level>int64_t(maxLevel))level=maxLevel;
        else if(level<int64_t(baseLevel))level=baseLevel;
        level-=int64_t(std::max<uint32_t>(baseLevel,spellLevel));
        levelTerm=double(level)*double(perLevel);
    }
    const auto scaled=[&](int32_t value){return int32_t(std::clamp(double(value)+levelTerm,-1000000.0,1000000.0));};
    int32_t a=scaled(low),b=scaled(high);if(a>b)std::swap(a,b);return {a,b};
}

inline int32_t localTotemHealthAtRoll(const std::pair<int32_t,int32_t>& range,uint32_t roll) {
    const uint32_t span=uint32_t(int64_t(range.second)-range.first);
    return range.first+int32_t(std::min(roll,span));
}

} // namespace wowee::game
