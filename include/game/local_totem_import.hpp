#pragma once
// the shaman's totem summons and the passive area aura their creature
// casts on itself (AzerothCore 4e80596): Spell::EffectSummonType's SUMMON_TYPE_TOTEM arm
// (SpellEffects.cpp:2425-2443), Totem::InitSummon (Totem.cpp:88-128: a
// passive totem casts creature spell 0 on itself, triggered) and
// UnitAura::FillTargetMap for APPLY_AREA_AURA_RAID with the totem as caster
// (SpellAuras.cpp:2814-2881).
#include "game/local_area_aura_import.hpp"
#include "game/local_spell_columns.hpp"
#include "game/local_spell_corrections.hpp"
#include "game/local_spell_ranks.hpp"
#include "game/local_totems.hpp"

#include <array>
#include <cmath>
#include <cstring>
#include <string>

namespace wowee::game {

/// SummonProperties.dbc Type SUMMON_TYPE_TOTEM and Category SUMMON_CATEGORY_ALLY
/// (SharedDefines.h:3514-3538).
inline constexpr uint32_t kSourceSummonTypeTotem = 4;
inline constexpr uint32_t kSourceSummonCategoryAlly = 1;
/// SpellAuraDefines.h: SPELL_AURA_MOD_STAT (29); 3.83 SPELL_AURA_MOD_POWER_REGEN
/// (85, misc POWER_MANA 0: Mana Spring) and SPELL_AURA_MOD_MELEE_HASTE (138:
/// Windfury Totem).
inline constexpr uint32_t kSourceAuraModStat = 29;
inline constexpr uint32_t kSourceAuraModPowerRegen = 85;
inline constexpr uint32_t kSourceAuraModMeleeHaste = 138;
/// 3.84 SPELL_AURA_MOD_CASTING_SPEED_NOT_STACK (65: Wrath of Air Totem),
/// SPELL_AURA_MOD_DAMAGE_DONE (13) and SPELL_AURA_MOD_HEALING_DONE (135:
/// Flametongue Totem).
inline constexpr uint32_t kSourceAuraModCastingSpeedNotStack = 65;
inline constexpr uint32_t kSourceAuraModDamageDone = 13;
inline constexpr uint32_t kSourceAuraModHealingDone = 135;
/// P13 SPELL_AURA_PERIODIC_ENERGIZE (24) of POWER_MANA (misc 0): Enamored Water
/// Spirit's Mana Spring (24853), an APPLY_AREA_AURA_PARTY of an infinite duration.
inline constexpr uint32_t kSourceAuraPeriodicEnergize = 24;

/// A totem's creature spell 0 in the 3.82 shape: APPLY_AREA_AURA_RAID on
/// TARGET_UNIT_CASTER, one radius, no duration record (the aura lasts as long
/// as the totem), CalcValue base points + 1 with the one die, and aura types
/// with local behaviour - armor (22, misc 1), an exclusive resistance (143,
/// a mask of magic schools), a stat (29, misc 0-4); 3.83 mana per five (85,
/// misc 0), melee haste (138); 3.84 casting speed (65, below 1000), spell
/// damage (13, magic schools) and healing (135) - or zero-amount markers.
/// Every behaviour effect carries the same amount: one application holds it.
/// 3.84 the row as SpellMgr::LoadSpellInfoCorrections leaves it, as
/// decodeClientSpell reads one: Strength of Earth's radii
/// (SpellInfoCorrections.cpp:943-948), Wrath of Air's and Flametongue's
/// targets on the caster (:127-136, :950-955).
template <class Tables>
inline bool decodeClientTotemAura(const Tables& t, uint32_t row, LocalSpellDefinition& d, std::string& why) {
    const uint32_t correctedId = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(correctedId, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    const auto i = [&](uint32_t c) { return int32_t(u(c)); };
    const auto f = [&](uint32_t c) { const uint32_t bits = u(c); float value; std::memcpy(&value, &bits, sizeof value); return value; };
    const auto fail = [&](const char* reason) { why = reason; return false; };
    if (u(0) != d.id) return fail("Totem aura record missing");
    // P13 an infinite duration record (SpellDuration -1, 24853) is the totem's lifetime as no record is.
    if (const auto durationId = u(40)) {
        const auto durationRow = t.durations ? Tables::lookup(t.durationIndex, durationId) : -1;
        if (durationRow < 0 || int32_t(t.durations->getUInt32(uint32_t(durationRow), 1)) != -1)
            return fail("A timed totem aura is not implemented");
    }
    if (u(28) != 1 || u(42) || u(204) || u(spell335::ProcFlags) || u(spell335::ProcCharges))
        return fail("A totem aura with a cast time, a cost or a proc is not implemented");
    // SpellBaseDamageBonusDone counts a MOD_DAMAGE_DONE of no equipped item only.
    if (i(68) != -1 || u(70)) return fail("A totem aura bound to an equipped item is not implemented");
    uint32_t radiusIndex = 0;
    uint8_t mask = 0;
    std::array<uint8_t, 3> types{};
    std::array<int32_t, 3> amounts{};
    std::array<uint32_t, 3> misc{};
    int32_t amount = 0;
    uint32_t periodicMs = 0;
    bool party = false;
    for (uint32_t effect = 0; effect < 3; ++effect) {
        const auto type = u(71 + effect);
        if (!type) continue;
        // P13 the party area aura of a mana energize (UnitAura::FillTargetMap, AnyGroupedUnitInObjectRangeCheck(raid false)).
        const bool energize = u(95 + effect) == kSourceAuraPeriodicEnergize && u(110 + effect) == 0 && u(98 + effect) && u(98 + effect) <= 60000;
        if (type == kSourceEffectApplyAreaAuraParty && energize) party = true;
        else if (type != kSourceEffectApplyAreaAuraRaid) return fail("A totem aura other than a raid area aura is not implemented");
        if (energize) { if (periodicMs && periodicMs != u(98 + effect)) return fail("Totem aura amplitudes that differ are not implemented"); periodicMs = u(98 + effect); }
        if (u(86 + effect) != kSourceTargetUnitCaster || u(89 + effect))
            return fail("A totem aura not anchored on the totem is not implemented");
        const auto radius = u(92 + effect);
        if (radiusIndex && radius != radiusIndex) return fail("Per-effect totem aura radii are not implemented");
        radiusIndex = radius;
        if (i(74 + effect) != 1 || f(77 + effect) != 0 || u(83 + effect) || (u(98 + effect) && !energize) ||
            f(spell335::EffectValueMultiplier + effect) != 0 || u(104 + effect) || u(107 + effect) ||
            u(113 + effect) || u(116 + effect) || f(119 + effect) != 0)
            return fail("A scaling, periodic or triggered totem aura effect is not implemented");
        for (uint32_t column = spell335::EffectClassMask + effect * 3; column < spell335::EffectClassMask + effect * 3 + 3; ++column)
            if (u(column)) return fail("A totem aura with a class mask is not implemented");
        const auto aura = u(95 + effect);
        const auto value = i(80 + effect) + 1;
        const auto m = u(110 + effect);
        const bool behaviour = (aura == kSourceAuraModResistance && m == 1) ||
            (aura == kSourceAuraModResistanceExclusive && m && !(m & ~126u)) ||
            (aura == kSourceAuraModStat && m <= 4) ||
            (aura == kSourceAuraModPowerRegen && m == 0) || (aura == kSourceAuraModMeleeHaste && m == 0) ||
            (aura == kSourceAuraModCastingSpeedNotStack && m == 0 && value > 0 && value < 1000) ||
            (aura == kSourceAuraModDamageDone && m && !(m & ~126u)) || (aura == kSourceAuraModHealingDone && !(m & ~127u)) || energize;
        if (!behaviour && value != 0) return fail("A totem aura type without local behaviour is not implemented");
        if (behaviour) {
            if (value <= 0 || value > 100000) return fail("Invalid totem aura amount");
            if (amount && value != amount) return fail("Totem aura effects of different amounts are not implemented");
            amount = value;
        }
        mask = uint8_t(mask | (1u << effect));
        types[effect] = uint8_t(aura);
        amounts[effect] = value;
        misc[effect] = m;
    }
    if (!(mask & 1) || !amount || !amounts[0]) return fail("A totem aura without an implemented effect is not implemented");
    if (party && (mask != 1 || u(72) || u(73))) return fail("A party totem aura beside another effect is not implemented");
    d.areaAuraParty = party;
    d.areaAuraPeriodicMs = periodicMs;
    const auto radiusRow = radiusIndex ? Tables::lookup(t.radiusIndex, radiusIndex) : -1;
    if (!t.radii || radiusRow < 0) return fail("Totem aura radius record missing");
    const auto radius = t.radii->getFloat(uint32_t(radiusRow), 1);
    if (!std::isfinite(radius) || radius <= 0 || radius > kLocalAreaAuraMaxRadius ||
        t.radii->getFloat(uint32_t(radiusRow), 2) != 0 || t.radii->getFloat(uint32_t(radiusRow), 3) != radius)
        return fail("Variable totem aura radius is not implemented");
    d.areaAuraProfile = kLocalAreaAuraProfileTotem;
    d.areaAuraEffectMask = mask;
    // The source effect columns every stacking rule reads (the effect count of
    // IsHighestExclusiveAuraEffect's tie-break, CanStackWith's aura types).
    d.effectMask = mask;
    for (uint32_t effect = 0; effect < 3; ++effect) {
        d.sourceEffect[effect] = uint8_t(u(71 + effect));
        d.effectAura[effect] = uint16_t(u(95 + effect));
    }
    d.areaAuraTypes = types;
    d.areaAuraAmounts = amounts;
    d.areaAuraMiscValues = misc;
    d.areaAuraRadius = radius;
    // Presentation, as decodeClientSpell keeps it: the owner's buff bar shows
    // the application under the aura spell's own name and icon.
    if (const auto name = t.spells->getString(row, 136); !name.empty() && name.size() <= 96) d.name = name;
    d.iconId = u(133); d.visualId = u(131); d.schoolMask = u(225);
    if (t.icons) if (const auto icon = Tables::lookup(t.iconIndex, d.iconId); icon >= 0) {
        d.iconPath = t.icons->getString(uint32_t(icon), 1);
        if (d.iconPath.size() > 256) d.iconPath.clear();
    }
    d.spellFamily = u(208);
    d.spellFamilyFlags = {u(209), u(210), u(211)};
    d.spellLevel = u(39); d.baseLevel = u(38); d.maxLevel = u(37);
    d.triggeredOnly = true; d.clientSpell = true;
    d.durationMs = 0; d.indefiniteDuration = false;
    return true;
}

/// 3.86 SPELL_AURA_PERIODIC_TRIGGER_SPELL (SpellAuraDefines.h) and
/// SPELL_ATTR5_EXTRA_INITIAL_PERIOD (SharedDefines.h: AttributesEx5 0x200).
inline constexpr uint32_t kSourceAuraPeriodicTriggerSpell = 23;
inline constexpr uint32_t kSourceAttr5ExtraInitialPeriod = 0x200;
/// 3.89 SPELL_EFFECT_DISPEL_MECHANIC (SharedDefines.h).
inline constexpr uint32_t kSourceEffectDispelMechanic = 108;

/// 3.86 a totem's creature spell 0 in the pulse shape (Magma, Earthbind): one
/// SPELL_AURA_PERIODIC_TRIGGER_SPELL on TARGET_UNIT_CASTER, no cast time,
/// cost or proc, no duration record or an infinite one (the aura lasts as
/// long as the totem). 3.87 a carrier of the class family (Healing Stream,
/// Tremor) is admitted too: its record (decodeClientTotemSpellRecord) carries
/// the family the owner's SPELLMOD_ACTIVATION_TIME reads at the summon
/// (AuraEffect::CalculatePeriodic, SpellAuraEffects.cpp:599-687; the haste
/// term is the totem's own UNIT_MOD_CAST_SPEED of 1).
/// The row is read as SpellInfoCorrections leaves it (Earthbind's
/// EXTRA_INITIAL_PERIOD, SpellInfoCorrections.cpp:394-400). 0: not a
/// periodic trigger carrier; 1: decoded into the summon definition; 2:
/// refused (the reason is set).
template <class Tables>
inline int decodeClientTotemPulse(const Tables& t, uint32_t row, LocalSpellDefinition& d, std::string& why) {
    const uint32_t id = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(id, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    bool periodic = false;
    for (uint32_t effect = 0; effect < 3; ++effect)
        if (u(71 + effect) == kSourceEffectApplyAura && u(95 + effect) == kSourceAuraPeriodicTriggerSpell) periodic = true;
    if (!periodic) return 0;
    const auto fail = [&](const char* reason) { why = reason; return 2; };
    if (u(72) || u(73)) return fail("A pulse totem aura with a second effect is not implemented");
    if (u(71) != kSourceEffectApplyAura || u(95) != kSourceAuraPeriodicTriggerSpell)
        return fail("A pulse totem aura whose trigger is not its first effect is not implemented");
    if (u(86) != kSourceTargetUnitCaster || u(89) || u(92)) return fail("A pulse totem aura not on the totem is not implemented");
    if (u(28) != 1 || u(42) || u(204) || u(spell335::ProcFlags) || u(spell335::ProcCharges))
        return fail("A pulse totem aura with a cast time, a cost or a proc is not implemented");
    if (const auto durationId = u(40)) {
        const auto durationRow = t.durations ? Tables::lookup(t.durationIndex, durationId) : -1;
        if (durationRow < 0 || int32_t(t.durations->getUInt32(uint32_t(durationRow), 1)) != -1)
            return fail("A timed pulse totem aura is not implemented");
    }
    const auto amplitude = u(98);
    if (!amplitude || amplitude > 60000) return fail("Invalid pulse totem amplitude");
    const auto trigger = u(116);
    if (!trigger || trigger == id) return fail("Pulse totem trigger spell missing");
    d.totemPulseAura = id;
    d.totemPulseSpell = trigger;
    d.totemPulseMs = amplitude;
    d.totemPulseAtApply = (u(9) & kSourceAttr5ExtraInitialPeriod) != 0;
    return 1;
}

/// 4.109 Stoneclaw Totem Effect: one SPELL_EFFECT_THREAT at
/// TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ENEMY, its value CalcValue's base
/// points plus the one die (Spell::EffectThreat: ThreatManager::AddThreat of
/// the totem at each creature hit), the radius from SpellRadius.dbc.
template <class Tables>
inline bool decodeClientStoneclawPulse(const Tables& t, uint32_t row, LocalSpellDefinition& d, std::string& why);
template <class Tables>
inline bool decodeClientTotemPulseRadius(const Tables& t, uint32_t radiusId, float& radius, std::string& why);

/// 3.87 the bare record of a spell the totem machinery reads but never casts
/// through the spell pipeline: a pulse carrier (its family for the owner's
/// modifiers, its damage class and bonus multiplier for
/// spell_sha_healing_stream_totem's SpellHealingBonusDone) and the scripted
/// heal (52042: its spell_bonus_data row, SPELL_ATTR1_NO_THREAT).
template <class Tables>
inline void decodeClientTotemSpellRecord(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const uint32_t id = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(id, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    const auto f = [&](uint32_t c) { const uint32_t bits = u(c); float value; std::memcpy(&value, &bits, sizeof value); return value; };
    d.id = id;
    if (const auto name = t.spells->getString(row, 136); !name.empty() && name.size() <= 96) d.name = name;
    d.clientSpell = true; d.triggeredOnly = true; d.triggeredChild = true;
    d.spellFamily = u(208); d.spellFamilyFlags = {u(209), u(210), u(211)};
    d.schoolMask = u(225); d.sourceDamageClass = uint8_t(u(213));
    d.spellLevel = u(39); d.baseLevel = u(38); d.maxLevel = u(37);
    d.iconId = u(133); d.visualId = u(131);
    d.sourceNoThreat = (u(5) & 0x400u) != 0;
    // SPELL_ATTR2_IGNORE_LINE_OF_SIGHT, which SpellInfoCorrections gives
    // Healing Stream's and Cleansing Totem's pulses and effects
    // (SpellInfoCorrections.cpp:4335-4339): Spell::CheckEffectTarget skips the
    // LOS check of their targets.
    d.sourceIgnoreLineOfSight = (u(6) & 0x4u) != 0;
    d.directEffectSlot = 0;
    for (unsigned e = 0; e < 3; ++e) { const float m = f(229 + e); d.bonusMultiplier[e] = std::isfinite(m) && m > 0 && m <= 100 ? m : 0.f; }
    d.durationMs = 0; d.indefiniteDuration = false;
}

/// 3.87 a Healing Stream pulse: one SPELL_EFFECT_DUMMY on
/// TARGET_UNIT_CASTER_AREA_PARTY (the owner's party around the totem), its
/// value CalcValue's base points plus the one die, the radius from
/// SpellRadius.dbc; the script's heal spell.
template <class Tables>
inline bool decodeClientHealingStreamPulse(const Tables& t, uint32_t row, LocalSpellDefinition& d, std::string& why) {
    const uint32_t id = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(id, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    const auto i = [&](uint32_t c) { return int32_t(u(c)); };
    const auto f = [&](uint32_t c) { const uint32_t bits = u(c); float value; std::memcpy(&value, &bits, sizeof value); return value; };
    const auto fail = [&](const char* reason) { why = reason; return false; };
    if (!localHealingStreamPulse(id)) return fail("Not a Healing Stream pulse");
    if (u(71) != 3 || u(72) || u(73)) return fail("A Healing Stream pulse other than one dummy effect is not implemented");
    if (u(86) != 20 || u(89)) return fail("A Healing Stream pulse other than the caster's party area is not implemented");
    if (i(74) != 1 || f(77) != 0 || u(83) || i(80) + 1 <= 0) return fail("A scaled or rolled Healing Stream value is not implemented");
    const auto radiusRow = t.radii ? Tables::lookup(t.radiusIndex, u(92)) : -1;
    if (radiusRow < 0) return fail("Healing Stream radius record missing");
    const auto radius = t.radii->getFloat(uint32_t(radiusRow), 1);
    if (!std::isfinite(radius) || radius <= 0 || radius > 30 || t.radii->getFloat(uint32_t(radiusRow), 3) != radius)
        return fail("Variable Healing Stream radius is not implemented");
    decodeClientTotemSpellRecord(t, row, d);
    d.heal = d.healMax = uint32_t(i(80) + 1);
    d.areaKind = 2; d.areaRadius = radius;
    d.totemHealSpell = kLocalHealingStreamHealSpell;
    return true;
}

/// 4.337 Mana Tide Totem's pulse (39610): one SPELL_EFFECT_DUMMY on
/// TARGET_UNIT_CASTER_AREA_PARTY, the radius from SpellRadius.dbc; its value
/// is the carrier aura's amount (spell_sha_mana_tide's CastCustomSpell with
/// SPELLVALUE_BASE_POINT0), CalcValue of the carrier's first effect.
template <class Tables>
inline bool decodeClientManaTidePulse(const Tables& t, uint32_t row, uint32_t carrierRow, LocalSpellDefinition& d, std::string& why) {
    const uint32_t id = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(id, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    const auto c = [&](uint32_t col) { return t.spells->getUInt32(carrierRow, col); };
    if (id != kLocalManaTidePulseSpell) { why = "Not a Mana Tide pulse"; return false; }
    if (u(71) != 3 || u(72) || u(73) || u(116)) { why = "A Mana Tide pulse other than one dummy effect is not implemented"; return false; }
    if (u(86) != 20 || u(89)) { why = "A Mana Tide pulse other than the caster's party area is not implemented"; return false; }
    const int32_t pct = int32_t(c(80)) + (int32_t(c(74)) == 1 ? 1 : 0);
    if (int32_t(c(74)) > 1 || c(83) || pct <= 0 || pct > 100) { why = "A scaled or rolled Mana Tide amount is not implemented"; return false; }
    float radius = 0;
    if (!decodeClientTotemPulseRadius(t, u(92), radius, why)) return false;
    decodeClientTotemSpellRecord(t, row, d);
    d.areaKind = 2; d.areaRadius = radius;
    d.totemManaTidePct = uint8_t(pct);
    return true;
}

template <class Tables>
inline bool decodeClientStoneclawPulse(const Tables& t, uint32_t row, LocalSpellDefinition& d, std::string& why) {
    const uint32_t id = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(id, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    const auto i = [&](uint32_t c) { return int32_t(u(c)); };
    const auto f = [&](uint32_t c) { const uint32_t bits = u(c); float value; std::memcpy(&value, &bits, sizeof value); return value; };
    if (u(71) != 63 || u(72) || u(73)) { why = "A Stoneclaw pulse other than one threat effect is not implemented"; return false; }
    if (u(86) != 22 || u(89) != 15) { why = "A Stoneclaw pulse other than the enemies around the totem is not implemented"; return false; }
    if (i(74) != 1 || f(77) != 0 || i(80) + 1 <= 0 || i(80) + 1 > 100000 || u(116)) { why = "Invalid Stoneclaw threat value"; return false; }
    float radius = 0;
    if (!decodeClientTotemPulseRadius(t, u(92), radius, why)) return false;
    decodeClientTotemSpellRecord(t, row, d);
    d.areaKind = 1; d.areaRadius = radius; d.effectMask = 1;
    d.totemThreat = i(80) + 1;
    return true;
}

/// 3.89 a pulse radius on the owner's party around the totem, as
/// SpellRadius.dbc gives it (one fixed radius, at most 30 yd).
template <class Tables>
inline bool decodeClientTotemPulseRadius(const Tables& t, uint32_t radiusId, float& radius, std::string& why) {
    const auto radiusRow = t.radii ? Tables::lookup(t.radiusIndex, radiusId) : -1;
    if (radiusRow < 0) { why = "Totem pulse radius record missing"; return false; }
    const auto value = t.radii->getFloat(uint32_t(radiusRow), 1);
    if (!std::isfinite(value) || value <= 0 || value > 30 || t.radii->getFloat(uint32_t(radiusRow), 3) != value) {
        why = "Variable totem pulse radius is not implemented"; return false;
    }
    radius = value;
    return true;
}

/// 3.89 Tremor Totem Effect: SPELL_EFFECT_DISPEL_MECHANIC only, every
/// effect on TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_PARTY (the owner's
/// party around the totem; Spell::InitExplicitTargets sets the source to the
/// caster). Spell::EffectDispelMechanic (SpellEffects.cpp:5174-5215) removes
/// every aura of the target whose SpellInfo::GetAllEffectsMechanicMask holds
/// the effect's MiscValue - all of them, since BasePoints is not 1 - after
/// Aura::CalcDispelChance, which is 100 for a creature's aura without
/// SPELL_AURA_MOD_DISPEL_RESIST. 0: not a mechanic dispel; 1: decoded;
/// 2: refused (the reason is set).
template <class Tables>
inline int decodeClientTotemMechanicDispel(const Tables& t, uint32_t row, LocalSpellDefinition& d, std::string& why) {
    const uint32_t id = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(id, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    const auto i = [&](uint32_t c) { return int32_t(u(c)); };
    bool mechanic = false;
    for (uint32_t effect = 0; effect < 3; ++effect) if (u(71 + effect) == kSourceEffectDispelMechanic) mechanic = true;
    if (!mechanic) return 0;
    const auto fail = [&](const char* reason) { why = reason; return 2; };
    uint32_t mask = 0, radiusId = 0;
    for (uint32_t effect = 0; effect < 3; ++effect) {
        if (!u(71 + effect)) continue;
        if (u(71 + effect) != kSourceEffectDispelMechanic) return fail("A mechanic dispel pulse beside another effect is not implemented");
        if (u(86 + effect) != 22 || u(89 + effect) != 33) return fail("A mechanic dispel pulse other than the party around the totem is not implemented");
        if (radiusId && u(92 + effect) != radiusId) return fail("Mechanic dispel effects of different radii are not implemented");
        radiusId = u(92 + effect);
        if (i(80 + effect) == 1) return fail("A mechanic dispel of one aura is not implemented");
        const auto value = u(110 + effect);
        if (!value || value >= 32) return fail("Invalid dispel mechanic");
        mask |= 1u << value;
    }
    float radius = 0;
    if (!decodeClientTotemPulseRadius(t, radiusId, radius, why)) return 2;
    decodeClientTotemSpellRecord(t, row, d);
    d.areaKind = 2; d.areaRadius = radius;
    d.totemDispelMechanicMask = mask;
    return 1;
}

/// 3.89 Cleansing Totem Pulse: one SPELL_EFFECT_DUMMY on
/// TARGET_UNIT_SRC_AREA_PARTY (the source the totem), and
/// spell_sha_cleansing_totem_pulse's HandleDummy (spell_shaman.cpp:536-556):
/// CastCustomSpell(the hit unit, 52025, EFFECT_1 base points 1, triggered,
/// the totem the original caster). 52025 is two SPELL_EFFECT_DISPEL on
/// TARGET_UNIT_TARGET_ALLY - poison and disease, CalcValue 1 each (the
/// custom 1 is SpellEffectInfo::CalcBaseValue's 0 before the one die) - and,
/// triggered, never meets Spell::CheckCast's SPELL_FAILED_NOTHING_TO_DISPEL.
template <class Tables>
inline bool decodeClientCleansingTotemPulse(const Tables& t, uint32_t row, uint32_t effectRow, LocalSpellDefinition& d,
                                            LocalSpellDefinition& effect, std::string& why) {
    const uint32_t id = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(id, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    const auto fail = [&](const char* reason) { why = reason; return false; };
    if (id != kLocalCleansingTotemPulseSpell) return fail("Not a Cleansing Totem pulse");
    if (u(71) != 3 || u(72) || u(73)) return fail("A Cleansing Totem pulse other than one dummy effect is not implemented");
    if (u(86) != 33 || u(89)) return fail("A Cleansing Totem pulse other than the party around the totem is not implemented");
    float radius = 0;
    if (!decodeClientTotemPulseRadius(t, u(92), radius, why)) return false;
    const uint32_t effectId = t.spells->getUInt32(effectRow, 0);
    const auto e = [&](uint32_t c) { return localCorrectedSpellColumn(effectId, c, [&](uint32_t col) { return t.spells->getUInt32(effectRow, col); }); };
    const auto ef = [&](uint32_t c) { const uint32_t bits = e(c); float value; std::memcpy(&value, &bits, sizeof value); return value; };
    if (effectId != kLocalCleansingTotemEffectSpell) return fail("Cleansing Totem effect record missing");
    std::array<uint8_t, 3> types{}, counts{};
    for (uint32_t k = 0; k < 3; ++k) {
        if (!e(71 + k)) continue;
        if (e(71 + k) != 38 || e(86 + k) != 21 || e(89 + k)) return fail("A Cleansing Totem effect other than dispels of its target is not implemented");
        const auto type = e(110 + k);
        if (type != 1 && type != 2 && type != 3 && type != 4 && type != 9) return fail("A dispel of this dispel type is not implemented");
        // The script's custom EFFECT_1 value 1 replaces that effect's base points.
        const int32_t base = k == 1 ? 0 : int32_t(e(80 + k));
        if (int32_t(e(74 + k)) != 1 || ef(77 + k) != 0 || base + 1 <= 0 || base + 1 > 255) return fail("Invalid dispel attempt count");
        types[k] = uint8_t(type); counts[k] = uint8_t(base + 1);
    }
    if (!counts[0] && !counts[1] && !counts[2]) return fail("Cleansing Totem effect without a dispel");
    decodeClientTotemSpellRecord(t, row, d);
    d.areaKind = 2; d.areaRadius = radius;
    d.totemDispelSpell = effectId;
    decodeClientTotemSpellRecord(t, effectRow, effect);
    effect.dispelTarget = 1; effect.dispelTypes = types; effect.dispelCounts = counts;
    return true;
}

/// The totem summon: one SPELL_EFFECT_SUMMON whose SummonProperties row is
/// SUMMON_CATEGORY_ALLY / SUMMON_TYPE_TOTEM in slot 1-4, at one of the four
/// caster-relative totem targets without a radius, of a totem creature whose
/// one creature spell is a 3.82 totem aura. 0: not a totem summon; 1: a
/// totem summon, decoded; 2: a totem summon, refused (the reason is set).
inline constexpr uint32_t kLocalSentryTotemSpell = 6495;
template <class Tables, class Unavailable>
inline int decodeClientTotemSummon(const Tables& t, uint32_t row, LocalSpellDefinition& d, Unavailable&& unavailable) {
    // the corrected row (Sentry Totem's radius, SpellInfoCorrections.cpp:957-961).
    const uint32_t correctedId = t.spells->getUInt32(row, 0);
    const auto u = [&](uint32_t c) { return localCorrectedSpellColumn(correctedId, c, [&](uint32_t col) { return t.spells->getUInt32(row, col); }); };
    const auto i = [&](uint32_t c) { return int32_t(u(c)); };
    const auto f = [&](uint32_t c) { const uint32_t bits = u(c); float value; std::memcpy(&value, &bits, sizeof value); return value; };
    // Lightwell: one SPELL_EFFECT_SUMMON at TARGET_DEST_DEST of a
    // SUMMON_CATEGORY_ALLY / SUMMON_TYPE_LIGHTWELL (11) row, of a spell_pri_lightwell
    // creature; Lightwell Charges' ProcCharges are its uses.
    if (u(71) == kSourceEffectSummon && t.summons && !u(72) && !u(73)) {
        const auto props = Tables::lookup(t.summonIndex, u(113));
        if (props >= 0 && t.summons->getUInt32(uint32_t(props), 3) == 11) {
            const auto refuse = [&](const std::string& reason) { unavailable(reason); return 2; };
            const auto* rank = localLightwellRank(u(110));
            const auto* creature = localTotemCreature(u(110));
            const auto charges = Tables::lookup(t.spellIndex, kLocalLightwellChargesSpell);
            const uint32_t uses = charges >= 0 ? t.spells->getUInt32(uint32_t(charges), spell335::ProcCharges) : 0;
            if (!rank || !creature || creature->spell0 || creature->spell1 || t.summons->getUInt32(uint32_t(props), 1) != kSourceSummonCategoryAlly ||
                u(86) != 87 || u(89) || u(116) || !uses || uses > 100 || !u(40))
                return refuse("A Lightwell other than the reference's is not implemented");
            d.lightwellEntry = u(110); d.lightwellRenewSpell = rank->renew; d.lightwellCharges = uint8_t(uses);
            return 1;
        }
    }
    int summon = -1;
    for (uint32_t effect = 0; effect < 3; ++effect) {
        if (u(71 + effect) != kSourceEffectSummon || !t.summons) continue;
        const auto props = Tables::lookup(t.summonIndex, u(113 + effect));
        if (props >= 0 && t.summons->getUInt32(uint32_t(props), 3) == kSourceSummonTypeTotem) summon = int(effect);
    }
    if (summon < 0) return 0;
    const auto k = uint32_t(summon);
    const auto refuse = [&](const std::string& reason) { unavailable(reason); return 2; };
    // Sentry Totem's inert DUMMY aura on the caster (spell_sha_sentry_totem
    // only ends a bind sight when it is removed).
    for (uint32_t effect = 0; effect < 3; ++effect)
        if (effect != k && u(71 + effect) &&
            !(correctedId == kLocalSentryTotemSpell && u(71 + effect) == kSourceEffectApplyAura && u(95 + effect) == 4 && u(86 + effect) == 1 && !u(116 + effect)))
            return refuse("A totem summon beside another effect is not implemented");
    const auto props = uint32_t(Tables::lookup(t.summonIndex, u(113 + k)));
    const auto slot = t.summons->getUInt32(props, 4);
    if (t.summons->getUInt32(props, 1) != kSourceSummonCategoryAlly || slot < 1 || slot > kLocalTotemSlots)
        return refuse("A totem outside the four totem slots is not implemented");
    // TARGET_SRC_CASTER with a caster-relative totem target and a radius
    // (Spell::SelectImplicitCasterDestTargets: the radius is the distance, not
    // below the caster's combat reach), for a guardian-summoning totem only.
    float placeDistance = 0;
    if (u(86 + k) == 22 && localTotemTarget(u(89 + k)) && u(92 + k)) {
        const auto radiusRow = t.radii ? Tables::lookup(t.radiusIndex, u(92 + k)) : -1;
        placeDistance = radiusRow >= 0 ? t.radii->getFloat(uint32_t(radiusRow), 1) : 0.f;
        if (!std::isfinite(placeDistance) || placeDistance <= 0 || placeDistance > 30)
            return refuse("A totem placed other than beside the caster is not implemented");
    } else if (!localTotemTarget(u(86 + k)) || u(89 + k) || u(92 + k))
        return refuse("A totem placed other than beside the caster is not implemented");
    const uint32_t totemTarget = placeDistance > 0 ? u(89 + k) : u(86 + k);
    const int32_t healthBase = i(80 + k), healthDie = i(74 + k);
    const float healthPerLevel = f(77 + k);
    if (healthDie < -1000000 || healthDie > 1000000 || !std::isfinite(healthPerLevel) ||
        std::abs(healthPerLevel) > 1000000 || u(116 + k))
        return refuse("Invalid totem health expression");
    // SpellEffectInfo::CalcValue: BasePoints plus no roll for zero, one for a
    // one-sided die, irand(1, DieSides) for a positive die and
    // irand(DieSides, 1) for a negative die. Preserve the complete interval;
    // the owner's level and SPELLMOD_EFFECT are applied when it is summoned.
    const int64_t healthLow64 = int64_t(healthBase) + (healthDie < 0 ? healthDie : healthDie ? 1 : 0);
    const int64_t healthHigh64 = int64_t(healthBase) + (healthDie < 0 ? 1 : healthDie);
    if (healthLow64 < -1000000 || healthHigh64 > 1000000 || healthLow64 > healthHigh64)
        return refuse("Invalid totem health expression");
    const int32_t healthLow = int32_t(healthLow64), healthHigh = int32_t(healthHigh64);
    const auto entry = u(110 + k);
    const auto* creature = localTotemCreature(entry);
    if (!creature) return refuse("Totem creature record missing");
    // a totem creature without creature spells (Sentry Totem, 3968):
    // Totem::InitSummon casts nothing, the totem only stands.
    if (!creature->spell0 && !creature->spell1 && placeDistance <= 0) {
        d.totemInert = true;
        d.totemSlot = uint8_t(slot);
        d.totemEntry = entry;
        d.totemTarget = uint8_t(totemTarget);
        d.totemHealth = healthLow;
        d.totemHealthMax = healthHigh;
        d.totemHealthPerLevel = healthPerLevel;
        return 1;
    }
    if (!creature->spell0) return refuse("Totem creature record missing");
    // Earth Elemental Totem's creature spell 0 (Totem::InitSummon casts it on
    // the totem): SPELL_EFFECT_SPAWN (an animation), TRIGGER_SPELL of the
    // server-side "Earth Totem Transform" (32184, spell_dbc: the totem's model;
    // absent from the client data, presentation only), and SPELL_EFFECT_SUMMON
    // of the guardian at TARGET_DEST_CASTER_SUMMON - SummonProperties
    // SUMMON_CATEGORY_ALLY / SUMMON_TYPE_GUARDIAN, the spell's duration.
    if (placeDistance > 0) {
        const auto row0 = Tables::lookup(t.spellIndex, creature->spell0);
        const auto a = [&](uint32_t c) { return row0 >= 0 ? t.spells->getUInt32(uint32_t(row0), c) : 0u; };
        const auto props = t.summons && row0 >= 0 ? Tables::lookup(t.summonIndex, a(115)) : -1;
        const auto duration = row0 >= 0 ? Tables::lookup(t.durationIndex, a(40)) : -1;
        const int32_t ms = duration >= 0 ? t.durations->getInt32(uint32_t(duration), 1) : 0;
        if (creature->spell1 || row0 < 0 || a(71) != 46 || a(72) != 64 || a(87) != 1 || Tables::lookup(t.spellIndex, a(117)) >= 0 ||
            a(73) != kSourceEffectSummon || a(88) != 32 || a(91) || props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 1 ||
            t.summons->getUInt32(uint32_t(props), 3) != 2 || (a(112) != kLocalGreaterEarthElementalEntry && a(112) != kLocalGreaterFireElementalEntry) ||
            ms <= 0 || ms > 600000)
            return refuse("A totem's guardian summon is not implemented");
        if (a(112) == kLocalGreaterFireElementalEntry) {
            // npc_pet_shaman_fire_elemental's spells as the client data gives
            // them: Fire Blast (SCHOOL_DAMAGE at the victim), Fire Nova
            // (SCHOOL_DAMAGE at TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ENEMY, a
            // cast time) and the Fire Shield pulse (the same area shape).
            const auto row = [&](uint32_t id) { return Tables::lookup(t.spellIndex, id); };
            const auto blast = row(kLocalFireElementalBlastSpell), nova = row(kLocalFireElementalNovaSpell), shield = row(kLocalFireElementalShieldSpell);
            if (blast < 0 || nova < 0 || shield < 0) return refuse("A totem's guardian summon is not implemented");
            const auto v = [&](int32_t r, uint32_t c) { return t.spells->getUInt32(uint32_t(r), c); };
            const auto fv = [&](int32_t r, uint32_t c) { const uint32_t bits = v(r, c); float value; std::memcpy(&value, &bits, sizeof value); return value; };
            const auto radiusOf = [&](int32_t r) { const auto rr = t.radii ? Tables::lookup(t.radiusIndex, v(r, 92)) : -1; return rr >= 0 ? t.radii->getFloat(uint32_t(rr), 1) : 0.f; };
            const auto rangeRow = t.ranges ? Tables::lookup(t.rangeIndex, v(blast, 46)) : -1;
            const float blastRange = rangeRow >= 0 ? t.ranges->getFloat(uint32_t(rangeRow), 3) : 0.f;
            const auto castRow = t.casts ? Tables::lookup(t.castIndex, v(nova, 28)) : -1;
            const int32_t novaCast = castRow >= 0 ? t.casts->getInt32(uint32_t(castRow), 1) : -1;
            const bool shapes = v(blast, 71) == 2 && v(blast, 86) == 6 && !v(blast, 89) && !v(blast, 72) && !v(blast, 73) && v(blast, 225) == 4 && fv(blast, 77) == 0 &&
                v(nova, 71) == 2 && v(nova, 86) == 22 && v(nova, 89) == 15 && !v(nova, 72) && !v(nova, 73) && v(nova, 225) == 4 && fv(nova, 77) == 0 &&
                v(shield, 71) == 2 && v(shield, 86) == 22 && v(shield, 89) == 15 && !v(shield, 72) && !v(shield, 73) && v(shield, 225) == 4 &&
                int32_t(v(blast, 74)) >= 1 && int32_t(v(nova, 74)) >= 1 && v(shield, 74) == 1 &&
                std::isfinite(blastRange) && blastRange > 0 && blastRange <= 100 && novaCast >= 0 && novaCast <= 10000 &&
                radiusOf(nova) > 0 && radiusOf(nova) <= 30 && radiusOf(shield) > 0 && radiusOf(shield) <= 30 &&
                std::isfinite(fv(shield, 77)) && fv(shield, 77) >= 0 && fv(shield, 77) <= 100;
            if (!shapes) return refuse("A totem's guardian summon is not implemented");
            d.guardianBlastMin = v(blast, 80) + 1; d.guardianBlastMax = v(blast, 80) + v(blast, 74);
            d.guardianNovaMin = v(nova, 80) + 1; d.guardianNovaMax = v(nova, 80) + v(nova, 74);
            d.guardianNovaCastMs = uint32_t(novaCast); d.guardianBlastRange = blastRange; d.guardianNovaRadius = radiusOf(nova);
            d.guardianShieldBase = v(shield, 80) + 1; d.guardianShieldPerLevel = fv(shield, 77); d.guardianShieldBaseLevel = v(shield, 38);
            d.guardianShieldRadius = radiusOf(shield);
        }
        // npc_pet_shaman_earth_elemental: Angered Earth (36213) - ATTACK_ME and
        // THREAT at TARGET_SRC_CASTER / TARGET_UNIT_SRC_AREA_ENEMY.
        const bool earth = a(112) == kLocalGreaterEarthElementalEntry;
        const auto taunt = earth ? Tables::lookup(t.spellIndex, kLocalAngeredEarthSpell) : -1;
        const auto b = [&](uint32_t c) { return taunt >= 0 ? t.spells->getUInt32(uint32_t(taunt), c) : 0u; };
        const auto tauntRadius = t.radii && taunt >= 0 ? Tables::lookup(t.radiusIndex, b(92)) : -1;
        const float radius = tauntRadius >= 0 ? t.radii->getFloat(uint32_t(tauntRadius), 1) : 0.f;
        const int32_t threat = int32_t(b(81)) + (b(75) == 1 ? 1 : 0);
        if (earth && (taunt < 0 || b(71) != 114 || b(86) != 22 || b(89) != 15 || b(72) != 63 || b(87) != 22 || b(90) != 15 || b(93) != b(92) || b(73) ||
            !std::isfinite(radius) || radius <= 0 || radius > 30 || threat <= 0 || threat > 100000))
            return refuse("A totem's guardian summon is not implemented");
        d.totemPlaceDistance = placeDistance;
        d.totemGuardianEntry = a(112);
        d.totemGuardianDurationMs = uint32_t(ms);
        if (earth) { d.guardianTauntRadius = radius; d.guardianTauntThreat = uint32_t(threat); }
        d.totemSlot = uint8_t(slot);
        d.totemEntry = entry;
        d.totemTarget = uint8_t(totemTarget);
        d.totemHealth = healthLow;
        d.totemHealthMax = healthHigh;
        d.totemHealthPerLevel = healthPerLevel;
        return 1;
    }
    // Totem::InitSummon also casts spell 1 on the totem: one shape, the
    // enemy area aura of MOD_ATTACKER_SPELL_AND_WEAPON_CRIT_CHANCE (Totem of
    // Wrath's 30708) - every enemy in its radius is critically hit more often.
    // Stoneclaw Totem. Creature spell 0, the passive the totem casts on
    // itself: PERIODIC_TRIGGER_SPELL (Stoneclaw Totem Effect) every amplitude
    // and PROC_TRIGGER_SPELL of Stoneclaw Stun on PROC_FLAG_TAKEN_DAMAGE at its
    // DBC chance (no spell_proc row). Creature spell 1, which InitSummon casts
    // as well: SCRIPT_EFFECT at the owner (TARGET_UNIT_MASTER) beside a dummy -
    // spell_sha_stoneclaw_totem casts 55277 with its value on each of the
    // owner's totems, and with value x Glyph of Stoneclaw Totem's amount on the
    // owner.
    if (creature->spell1) {
        const auto row0 = Tables::lookup(t.spellIndex, creature->spell0);
        const auto row1 = Tables::lookup(t.spellIndex, creature->spell1);
        const auto a = [&](uint32_t c) { return row0 >= 0 ? t.spells->getUInt32(uint32_t(row0), c) : 0u; };
        const auto b = [&](uint32_t c) { return row1 >= 0 ? t.spells->getUInt32(uint32_t(row1), c) : 0u; };
        const auto stunRow = Tables::lookup(t.spellIndex, a(117));
        const auto absorbRow = Tables::lookup(t.spellIndex, kLocalStoneclawAbsorbSpell);
        const int32_t absorb = int32_t(b(80)) + (b(74) == 1 ? 1 : 0);
        if (row0 >= 0 && row1 >= 0 && stunRow >= 0 && absorbRow >= 0 &&
            a(71) == kSourceEffectApplyAura && a(95) == kSourceAuraPeriodicTriggerSpell && a(86) == 1 && !a(89) && a(116) && a(98) && a(98) <= 60000 &&
            a(72) == kSourceEffectApplyAura && a(96) == 42 && a(87) == 1 && !a(90) && !a(73) &&
            a(spell335::ProcFlags) == 0x100000u && a(35) > 0 && a(35) <= 100 && !a(spell335::ProcCharges) && a(28) == 1 && !a(42) && !a(204) &&
            b(71) == 77 && b(86) == 27 && !b(89) && b(72) == kSourceEffectApplyAura && b(96) == 4 && !b(73) && b(74) <= 1 && absorb > 0 && absorb <= 100000) {
            d.totemPulseAura = creature->spell0;
            d.totemPulseSpell = a(116);
            d.totemPulseMs = a(98);
            d.totemPulseAtApply = (a(9) & kSourceAttr5ExtraInitialPeriod) != 0;
            d.stoneclawAbsorb = uint32_t(absorb);
            d.stoneclawAbsorbSpell = kLocalStoneclawAbsorbSpell;
            d.stoneclawStunSpell = a(117);
            d.stoneclawStunChance = uint8_t(a(35));
            d.totemSlot = uint8_t(slot);
            d.totemEntry = entry;
            d.totemTarget = uint8_t(u(86 + k));
            d.totemHealth = healthLow;
            d.totemHealthMax = healthHigh;
            d.totemHealthPerLevel = healthPerLevel;
            return 1;
        }
    }
    // Grounding Totem. Creature spell 0, which the passive totem casts
    // on itself: APPLY_AREA_AURA_PARTY of SPELL_AURA_SPELL_MAGNET, one charge,
    // no duration. Creature spell 1 (InitSummon casts it too): a
    // PERIODIC_TRIGGER_SPELL of spell 0 every amplitude, on the totem.
    if (creature->spell1) {
        const auto row0 = Tables::lookup(t.spellIndex, creature->spell0);
        const auto row1 = Tables::lookup(t.spellIndex, creature->spell1);
        const auto a = [&](uint32_t c) { return row0 >= 0 ? t.spells->getUInt32(uint32_t(row0), c) : 0u; };
        const auto b = [&](uint32_t c) { return row1 >= 0 ? t.spells->getUInt32(uint32_t(row1), c) : 0u; };
        const auto radiusRow = t.radii && row0 >= 0 ? Tables::lookup(t.radiusIndex, a(92)) : -1;
        const float radius = radiusRow >= 0 ? t.radii->getFloat(uint32_t(radiusRow), 1) : 0.f;
        if (row0 >= 0 && row1 >= 0 && a(71) == 35 && a(95) == 96 && a(86) == 1 && !a(89) && !a(72) && !a(73) &&
            a(spell335::ProcCharges) == 1 && std::isfinite(radius) && radius > 0 && radius <= 40 &&
            b(71) == kSourceEffectApplyAura && b(95) == kSourceAuraPeriodicTriggerSpell && b(86) == 1 && !b(89) &&
            b(116) == creature->spell0 && b(98) && b(98) <= 60000 && !b(72) && !b(73)) {
            d.totemMagnetRadius = radius;
            d.totemMagnetRefreshMs = b(98);
            d.totemSlot = uint8_t(slot);
            d.totemEntry = entry;
            d.totemTarget = uint8_t(u(86 + k));
            d.totemHealth = healthLow;
            d.totemHealthMax = healthHigh;
            d.totemHealthPerLevel = healthPerLevel;
            return 1;
        }
    }
    if (creature->spell1) {
        const auto row1 = Tables::lookup(t.spellIndex, creature->spell1);
        if (row1 < 0) return refuse("A totem's second creature spell is not implemented");
        const auto v = [&](uint32_t c) { return t.spells->getUInt32(uint32_t(row1), c); };
        const auto radiusRow = t.radii ? Tables::lookup(t.radiusIndex, v(92)) : -1;
        const float radius = radiusRow >= 0 ? t.radii->getFloat(uint32_t(radiusRow), 1) : 0.f;
        const int32_t pct = int32_t(v(80)) + (v(74) == 1 ? 1 : 0);
        if (v(71) != 129 || v(95) != 197 || v(86) != 1 || v(89) || v(72) || v(73) || v(74) > 1 || v(116) ||
            !(radius > 0) || radius > kLocalAreaAuraMaxRadius || (radiusRow >= 0 && t.radii->getFloat(uint32_t(radiusRow), 3) != radius) ||
            pct <= 0 || pct > 100)
            return refuse("A totem's second creature spell is not implemented");
        d.totemEnemyCritPct = uint8_t(pct);
        d.totemEnemyCritRadius = radius;
    }
    const auto auraRow = Tables::lookup(t.spellIndex, creature->spell0);
    const auto creatureSpell = "Totem creature spell " + std::to_string(creature->spell0) + ": ";
    if (auraRow < 0) return refuse(creatureSpell + "record missing");
    std::string why;
    // Totem::InitStats: a creature spell with a cast time
    // (SpellInfo::CalcCastTime, its SpellCastTimes base above 0) makes the
    // totem TOTEM_ACTIVE - TotemAI casts it at a victim, and Totem::InitSummon
    // casts nothing on the totem. Its shape is checked where the children
    // are admitted.
    const auto castRow = t.casts ? Tables::lookup(t.castIndex, t.spells->getUInt32(uint32_t(auraRow), 28)) : -1;
    if (castRow >= 0 && t.casts->getInt32(uint32_t(castRow), 1) > 0) {
        d.totemActiveSpell = creature->spell0;
        d.totemSlot = uint8_t(slot);
        d.totemEntry = entry;
        d.totemTarget = uint8_t(u(86 + k));
        d.totemHealth = healthLow;
        d.totemHealthMax = healthHigh;
        d.totemHealthPerLevel = healthPerLevel;
        d.totemHealthPctOwner = d.id == 16190; // Mana Tide Totem: CountPctFromMaxHealth(10)
        return 1;
    }
    // a pulse totem's carrier, else the 3.82 raid aura.
    const int pulse = decodeClientTotemPulse(t, uint32_t(auraRow), d, why);
    if (pulse == 2) return refuse(creatureSpell + why);
    if (!pulse) {
        LocalSpellDefinition aura; aura.id = creature->spell0;
        if (!decodeClientTotemAura(t, uint32_t(auraRow), aura, why)) return refuse(creatureSpell + why);
        d.totemAuraSpell = creature->spell0;
    }
    d.totemSlot = uint8_t(slot);
    d.totemEntry = entry;
    d.totemTarget = uint8_t(u(86 + k));
    d.totemHealth = healthLow;
    d.totemHealthMax = healthHigh;
    d.totemHealthPerLevel = healthPerLevel;
    d.totemHealthPctOwner = d.id == 16190; // Mana Tide Totem
    return 1;
}

} // namespace wowee::game
