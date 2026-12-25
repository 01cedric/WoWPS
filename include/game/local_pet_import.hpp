#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_pet.hpp"
#include "game/local_hunter_pet.hpp"
#include "game/local_spell_columns.hpp"
#include "pipeline/dbc_loader.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>

// P03/D1 source decoding for owned creatures.
//
// Two profiles are admitted, both column-pinned against the player's own
// Spell.dbc rather than transcribed: every gameplay column of the reviewed rows
// is compared with matchesClientSourceColumns, and any deviation rejects the
// whole spell with a stated reason. The numbers the ruleset then runs on - the
// creature entry and the focus granted - are read back out of the record; the
// pins are a validation gate and never a source of data.
//
//   SPELL_EFFECT_SUMMON_PET (56)  - SharedDefines.h; Spell.cpp::EffectSummonPet.
//     Verified against the client's Spell.dbc: 51 rows carry effect 56, all of
//     them in effect slot 0 and none of them with a trigger spell, proc family
//     or chain target. Their implicit target is Targets::TARGET_DEST_CASTER_SUMMON
//     (32) - the summon spawn point beside the caster - and NOT
//     TARGET_UNIT_CASTER (1); 34 rows share that shape with a nonzero creature
//     entry and the infinite SpellDuration row 21, the remaining 17 differ by
//     implicit target, spawn radius or a zero entry.
//     Admission is restricted to the five rows reviewed here, which are also
//     the only effect-56 rows any class SkillLineAbility line teaches with a
//     creature entry to summon: 688, 691, 697, 712 and 30146. Call Pet (883) is
//     taught by the Hunter line but names no creature - its EffectMiscValue is
//     zero because the beast comes from the stable, which P07 owns - and the
//     other 45 rows are quest, test and creature scripts no class line teaches.
//     Effect 28 (SPELL_EFFECT_SUMMON) is NOT admitted: its guardian/totem
//     classification lives in SummonProperties.dbc, which the supplied client
//     data set does not contain, and guessing it would invent a lifecycle P08
//     owns.
//
//   Go for the Throat (34950/34954) - spell_hunter.cpp::spell_hun_go_for_the_throat.
//     A ranged critical trigger on the hunter that energizes the owned pet's
//     focus. CheckProc requires an actual pet; HandleEffectProc adds the aura
//     effect amount to POWER_FOCUS. Verified against the client's own records:
//     Talent.dbc 1818 (tab 363, Marksmanship - not Beast Mastery) carries both
//     ranks, the parent aura effect's own base points are -1 (an amount of
//     zero), and the focus actually granted is the base amount of the triggered
//     child energize, 34952 for rank 1 and 34953 for rank 2, which targets
//     Targets::TARGET_UNIT_PET (5) with EffectMiscValue POWER_FOCUS. The
//     client's ProcFlags word is 0x40140: the two ranged done bits plus
//     PROC_FLAG_DONE_PERIODIC. Only the ranged done events are reviewed as
//     recipients of this talent, so the runtime filter is the record's own word
//     narrowed to them, matching the reference spell_proc row for this family;
//     the periodic bit is inert in the source because the aura additionally
//     carries an EffectSpellClassMask, which this ruleset does not yet apply.
namespace wowee::game {

/// Targets::TARGET_UNIT_CASTER / TARGET_UNIT_PET / TARGET_DEST_CASTER_SUMMON
/// from the 3.3.5 implicit target enum.
inline constexpr uint32_t kSourceTargetUnitCaster = 1;
inline constexpr uint32_t kSourceTargetUnitPet = 5;
inline constexpr uint32_t kSourceTargetDestCasterSummon = 32;
/// SharedDefines.h effect ids used here.
inline constexpr uint32_t kSourceEffectApplyAura = 6;
inline constexpr uint32_t kSourceEffectSummon = 28;
inline constexpr uint32_t kSourceEffectEnergize = 30;
inline constexpr uint32_t kSourceEffectSummonPet = 56;
/// SPELL_AURA_PROC_TRIGGER_SPELL.
inline constexpr uint32_t kSourceAuraProcTriggerSpell = 42;
/// Powers::POWER_FOCUS.
inline constexpr uint8_t kSourcePowerFocus = 2;
/// ProcFlags ranged done bits: DONE_RANGED_AUTO_ATTACK | DONE_SPELL_RANGED_DMG_CLASS.
inline constexpr uint32_t kSourceProcFlagsRangedDone = 0x40u | 0x100u;
/// PROC_FLAG_DONE_PERIODIC. The client's own word for this talent carries it,
/// but the reviewed recipient set is the ranged one; see the note above.
inline constexpr uint32_t kSourceProcFlagsDonePeriodic = 0x40000u;
/// Talent.dbc row that teaches both Go for the Throat ranks.
inline constexpr uint32_t kSourceGoForTheThroatTalentId = 1818;

struct ClientSpellTables;

/// The same all-columns comparison detail::matchesClientTalentSource performs
/// for talent sources, written as a template so the two decoders below keep
/// working with any source table view - the import's own tables, and a test
/// harness's patched one. Every column named here must carry the listed value
/// and every column not named must be zero, so an unreviewed cost, condition,
/// secondary effect or attribute rejects the whole row. Columns 131-203 are
/// presentation (visual, name, rank and their locale masks), never gameplay.
template <class Tables>
inline bool matchesClientSourceColumns(const Tables& t, uint32_t row,
        std::initializer_list<std::pair<uint32_t, uint32_t>> populated) {
    for (uint32_t col = 1; col < 234; ++col) {
        if (col >= 131 && col <= 203) continue;
        uint32_t expected = 0;
        for (const auto& [key, value] : populated) if (key == col) { expected = value; break; }
        if (t.spells->getUInt32(row, col) != expected) return false;
    }
    return true;
}

/// One reviewed SPELL_EFFECT_SUMMON_PET row, by the columns that legitimately
/// differ between them. Everything else is identical across the five and is
/// pinned inline below. The creature entry is deliberately NOT here: it is the
/// one number the ruleset runs on, and it is read back out of the record.
struct ClientSummonPetProfile {
    uint32_t id;             ///< Spell.dbc id
    uint32_t attributesEx5;  ///< column 9
    uint32_t level;          ///< columns 38 and 39
    uint32_t reagent;        ///< column 52, the reagent item this rank names
    uint32_t reagentCount;   ///< column 60
    uint32_t basePoints;     ///< column 80
    uint32_t manaPercent;    ///< column 204
};
inline constexpr ClientSummonPetProfile kClientSummonPetProfiles[] = {
    {688,    0,  1,    0, 0, 4294967295u, 64},  // Summon Imp
    {697,    2, 10, 6265, 1,           0, 80},  // Summon Voidwalker
    {712,    2, 20, 6265, 1,           0, 80},  // Summon Succubus
    {691,    2, 30, 6265, 1,           0, 80},  // Summon Felhunter
    {30146,  2, 50, 6265, 1,           0, 80},  // Summon Felguard
    // the Abyss Shard 20534's on-use Summon Voidwalker: 697's record without its 80 % mana cost or attributesEx5
    // ("Casts your Summon Voidwalker spell with no mana requirement"; no spell_script_names row) - Spell::EffectSummonPet's Voidwalker.
    {25112,  0, 10, 6265, 1,           0,  0},  // Summon Voidwalker (Abyss Shard)
};
inline const ClientSummonPetProfile* clientSummonPetProfile(uint32_t id) {
    for (const auto& candidate : kClientSummonPetProfiles)
        if (candidate.id == id) return &candidate;
    return nullptr;
}

/// Decode a summon whose only effect creates the caster's controlled pet.
/// Returns true when this spell is such a summon; the caller then skips the
/// ordinary damage/heal/buff effect rules for it.
template <class Tables>
inline bool decodeClientSummonPetProfile(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    const auto* profile = clientSummonPetProfile(d.id);
    if (!profile || u(0) != d.id) return false;
    // One summon effect and nothing beside it.
    unsigned summonSlot = 3;
    for (uint32_t effect = 0; effect < 3; ++effect) {
        const auto type = u(71 + effect);
        if (!type) continue;
        // SPELL_EFFECT_SUMMON needs its SummonProperties record to say whether
        // the result is a guardian, a totem or a pet; that table is not in the
        // supplied client data, so the effect is rejected rather than guessed.
        if (type == kSourceEffectSummon) return false;
        if (type != kSourceEffectSummonPet) return false;
        if (summonSlot != 3) return false; // A second summon effect is not a reviewed shape.
        summonSlot = effect;
    }
    // Every reviewed row summons out of effect slot zero.
    if (summonSlot != 0) return false;
    // The creature entry is the record's own; it is echoed into the pin below
    // so that every other column is still compared against the reviewed shape.
    const auto entry = u(110 + summonSlot);
    if (!entry) return false;
    // Caster-summon targeted, no secondary target, no spawn radius, no chained
    // trigger, no proc family, no charges, no reagent beyond the named one and
    // no second or third effect. Presentation columns 131-203 are not gameplay.
    if (!matchesClientSourceColumns(t, row,
        {{4, 65536u}, {5, 131073u}, {9, profile->attributesEx5}, {28, 7u}, {31, 15u},
         {35, 101u}, {38, profile->level}, {39, profile->level}, {40, 21u}, {46, 1u},
         {52, profile->reagent}, {60, profile->reagentCount}, {68, 4294967295u},
         {71, kSourceEffectSummonPet}, {74, 1u}, {80, profile->basePoints},
         {86, kSourceTargetDestCasterSummon}, {110, entry}, {204, profile->manaPercent},
         {205, 133u}, {206, 1500u}, {208, 5u}, {209, 536870912u}, {213, 1u}, {214, 1u},
         {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}, {225, 32u}}))
        return false;
    // SPELL_EFFECT_SUMMON_PET keeps the summon until it is dismissed, so the
    // record's own SpellDuration row has to be the infinite one; a finite one
    // would be a guardian lifecycle this package does not own. Its cast is the
    // fixed ten-second summon and its range record is the self range.
    const auto duration = Tables::lookup(t.durationIndex, u(40));
    const auto cast = Tables::lookup(t.castIndex, u(28));
    const auto range = Tables::lookup(t.rangeIndex, u(46));
    if (duration < 0 || cast < 0 || range < 0 ||
        t.durations->getInt32(duration, 1) != -1 || t.durations->getInt32(duration, 2) ||
        t.durations->getInt32(duration, 3) != -1 ||
        t.casts->getInt32(cast, 1) != 10000 || t.casts->getInt32(cast, 2) ||
        t.casts->getInt32(cast, 3) != 10000 ||
        t.ranges->getFloat(range, 1) != 0 || t.ranges->getFloat(range, 2) != 0 ||
        t.ranges->getFloat(range, 3) != 0 || t.ranges->getFloat(range, 4) != 0 ||
        t.ranges->getUInt32(range, 5))
        return false;
    d.summonPetEntry = entry;
    d.summonPetKind = uint8_t(LocalPetKind::Controlled);
    d.summonPetEffectSlot = uint8_t(summonSlot);
    d.summonPetDurationMs = 0;
    return true;
}

/// 4.111 Shadowfiend (34433): Spell::EffectSummonType's SUMMON_CATEGORY_PET
/// arm, Spell::SummonGuardian - SPELL_EFFECT_SUMMON of the creature at
/// TARGET_DEST_TARGET_ENEMY whose SummonProperties row is SUMMON_CATEGORY_PET /
/// SUMMON_TYPE_PET (a controllable Guardian, Map::SummonCreature), timed by
/// the record's duration, beside a TRIGGER_SPELL at the caster of 41967 "Pet
/// Aggro Spell", a spell_dbc row without an effect (and absent from the client
/// data) - it does nothing.
/// 4.1901 a guardian at the cast's ground point (Inferno 1122): SPELL_EFFECT_SUMMON of one creature at a destination
/// target (TARGET_UNIT_DEST_AREA_ENEMY / TARGET_DEST_DEST: the spell takes TARGET_FLAG_DEST_LOCATION and
/// Spell::EffectSummonType places the summon at destTarget) whose SummonProperties row is SUMMON_CATEGORY_PET with
/// the minion type (Spell::SummonGuardian), timed by the record's duration, beside one TRIGGER_SPELL at
/// TARGET_DEST_DEST - EffectTriggerSpell casts that spell, triggered, at the same point (Inferno Effect 22703).
template <class Tables>
inline bool decodeClientDestGuardianSummon(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    if (u(0) != d.id || !t.summons || d.itemSpell || d.triggeredOnly) return false;
    // (one summon: SummonProperties 711 is not in Spell::EffectSummonType's numSummons list, so the effect value is unread)
    if (u(71) != kSourceEffectSummon || (u(86) != 16 && u(86) != 87) || u(89) || !u(110) || u(116)) return false;
    if (u(72) != 64 || u(87) != 87 || u(90) || !u(117) || u(73) || u(34) || u(36)) return false;
    if (Tables::lookup(t.spellIndex, u(117)) < 0) return false;
    const auto props = Tables::lookup(t.summonIndex, u(113));
    if (props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 2 || t.summons->getUInt32(uint32_t(props), 3) != 3) return false;
    const auto duration = Tables::lookup(t.durationIndex, u(40));
    if (duration < 0) return false;
    const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
    if (ms <= 0 || ms > 600000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
    d.summonPetEntry = u(110);
    d.summonPetKind = uint8_t(LocalPetKind::Guardian);
    d.summonPetEffectSlot = 0;
    d.summonPetDurationMs = uint32_t(ms);
    d.summonGuardianAtDest = true;
    d.destTriggerSpell = u(117);
    return true;
}
template <class Tables>
inline bool decodeClientGuardianSummon(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    // Dancing Rune Weapon (spell_dk_dancing_rune_weapon): the rune weapon
    // 27893 at the enemy for the spell's duration, and the DK's DUMMY whose proc
    // repeats each of the DK's own hits there for half its damage (the weapon has
    // no attack of its own: HandleProc deals the copies).
    if (d.id == kLocalDancingRuneWeaponSpell && u(0) == d.id && t.summons && u(71) == kSourceEffectSummon && u(110) == kLocalDancingRuneWeaponEntry &&
        u(72) == 6 && u(96) == 4 && u(87) == 1 && u(73) == 6 && u(97) == 4 && u(88) == 6) {
        const auto duration = Tables::lookup(t.durationIndex, u(40));
        if (duration < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
        if (ms <= 0 || ms > 60000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
        d.summonPetEntry = kLocalDancingRuneWeaponEntry;
        d.summonPetKind = uint8_t(LocalPetKind::Guardian);
        d.summonPetEffectSlot = 0;
        d.summonPetDurationMs = uint32_t(ms);
        d.summonGuardianAtTarget = true;
        d.summonGuardianStationary = true;
        d.durationMs = uint32_t(ms);
        return true;
    }
    // Force of Nature: the summon at the explicit destination
    // (TARGET_UNIT_DEST_AREA_ENTRY of SPELL_EFFECT_SUMMON: the destination, no
    // unit), three of NPC_TREANT (SummonProperties 1562, SUMMON_CATEGORY_PET /
    // SUMMON_TYPE_PET), beside a PERIODIC_DUMMY on the enemies there that no
    // script handles (inert).
    if (d.id == kLocalForceOfNatureSpell && u(0) == d.id && t.summons) {
        const auto props = Tables::lookup(t.summonIndex, u(113));
        if (props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 2 || t.summons->getUInt32(uint32_t(props), 3) != 1) return false;
        if (u(71) != kSourceEffectSummon || u(86) != 8 || u(89) || u(116) || u(110) != kLocalTreantEntry || u(74) != 1) return false;
        const int32_t count = int32_t(u(80)) + 1;
        if (count < 1 || count > 5) return false;
        if (u(72) != kSourceEffectApplyAura || u(96) != 226 || u(87) != 16 || u(117) || u(73)) return false;
        const auto duration = Tables::lookup(t.durationIndex, u(40));
        if (duration < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
        if (ms <= 0 || ms > 600000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
        d.summonPetEntry = kLocalTreantEntry;
        d.summonPetKind = uint8_t(LocalPetKind::Guardian);
        d.summonPetEffectSlot = 0;
        d.summonPetDurationMs = uint32_t(ms);
        d.summonGuardianAtTarget = true;
        d.summonGuardianCount = uint8_t(count);
        return true;
    }
    // Mirror Image: EFFECT_1's TRIGGER_SPELL 58832 casts three summons of
    // NPC_MIRROR_IMAGE (58833 / 58831 / 58834, each SPELL_EFFECT_SUMMON at a
    // caster-relative destination, SummonProperties 1021) for their duration.
    if (d.id == kLocalMirrorImageSpell && u(0) == d.id && u(72) == 64 && u(87) == 1 && u(117) == kLocalMirrorImageTrigger) {
        const auto trig = Tables::lookup(t.spellIndex, kLocalMirrorImageTrigger);
        if (trig < 0) return false;
        uint32_t count = 0, ms = 0;
        for (unsigned k = 0; k < 3; ++k) {
            if (t.spells->getUInt32(uint32_t(trig), 71 + k) != 64) return false;
            const auto child = Tables::lookup(t.spellIndex, t.spells->getUInt32(uint32_t(trig), 116 + k));
            if (child < 0) return false;
            const auto c = [&](uint32_t col) { return t.spells->getUInt32(uint32_t(child), col); };
            if (c(71) != kSourceEffectSummon || c(110) != kLocalMirrorImageEntry || c(72) || c(73)) return false;
            const auto duration = Tables::lookup(t.durationIndex, c(40));
            if (duration < 0) return false;
            const int32_t childMs = t.durations->getInt32(uint32_t(duration), 1);
            if (childMs <= 0 || childMs > 600000 || (ms && uint32_t(childMs) != ms)) return false;
            ms = uint32_t(childMs); ++count;
        }
        d.summonPetEntry = kLocalMirrorImageEntry;
        d.summonPetKind = uint8_t(LocalPetKind::Guardian);
        d.summonPetEffectSlot = 1;
        d.summonPetDurationMs = ms;
        d.summonGuardianAtCaster = true;
        d.summonGuardianCount = uint8_t(count);
        return true;
    }
    // Summon Water Elemental: spell_mage_summon_water_elemental's DUMMY casts
    // 70907 (Glyph of Eternal Water's permanent 70908 is not admitted), one
    // SPELL_EFFECT_SUMMON of NPC_WATER_ELEMENTAL beside the caster (SummonProperties
    // 1561, SUMMON_CATEGORY_PET / SUMMON_TYPE_PET) for its duration.
    if (d.id == kLocalWaterElementalSpell && u(0) == d.id && u(71) == 3 && u(86) == 47 && !u(72) && !u(73) && t.summons && t.radii) {
        const auto child = Tables::lookup(t.spellIndex, kLocalWaterElementalSummon);
        if (child < 0) return false;
        const auto c = [&](uint32_t col) { return t.spells->getUInt32(uint32_t(child), col); };
        if (c(71) != kSourceEffectSummon || c(110) != kLocalWaterElementalEntry || c(86) != 47 || c(72) || c(73) || c(74) != 1 || c(80)) return false;
        const auto props = Tables::lookup(t.summonIndex, c(113));
        if (props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 2 || t.summons->getUInt32(uint32_t(props), 3) != 1) return false;
        const auto radiusRow = Tables::lookup(t.radiusIndex, c(92));
        const float dist = radiusRow < 0 ? -1.f : t.radii->getFloat(uint32_t(radiusRow), 1);
        if (!std::isfinite(dist) || dist < 0.f || dist > 40.f) return false;
        const auto duration = Tables::lookup(t.durationIndex, c(40));
        if (duration < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
        if (ms <= 0 || ms > 600000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
        d.summonPetEntry = kLocalWaterElementalEntry;
        d.summonPetKind = uint8_t(LocalPetKind::Guardian);
        d.summonPetEffectSlot = 0;
        d.summonPetDurationMs = uint32_t(ms);
        d.summonGuardianAtCaster = true;
        d.summonGuardianDist = dist;
        d.summonGuardianAngle = 0.f;
        d.summonGuardianCount = 1;
        return true;
    }
    // Feral Spirit: two of NPC_FERAL_SPIRIT at TARGET_DEST_CASTER_FRONT
    // (the effect radius ahead of the caster), SummonProperties 1161
    // (SUMMON_CATEGORY_PET / SUMMON_TYPE_PET), no other effect.
    if (d.id == kLocalFeralSpiritSpell && u(0) == d.id && t.summons && t.radii) {
        const auto props = Tables::lookup(t.summonIndex, u(113));
        if (props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 2 || t.summons->getUInt32(uint32_t(props), 3) != 1) return false;
        if (u(71) != kSourceEffectSummon || u(86) != 47 || u(116) || u(110) != kLocalSpiritWolfEntry || u(74) != 1 || u(72) || u(73)) return false;
        const int32_t count = int32_t(u(80)) + 1;
        if (count < 1 || count > 5) return false;
        const auto radiusRow = Tables::lookup(t.radiusIndex, u(92));
        const float dist = radiusRow < 0 ? -1.f : t.radii->getFloat(uint32_t(radiusRow), 1);
        if (!std::isfinite(dist) || dist < 0.f || dist > 40.f) return false;
        const auto duration = Tables::lookup(t.durationIndex, u(40));
        if (duration < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
        if (ms <= 0 || ms > 600000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
        d.summonPetEntry = kLocalSpiritWolfEntry;
        d.summonPetKind = uint8_t(LocalPetKind::Guardian);
        d.summonPetEffectSlot = 0;
        d.summonPetDurationMs = uint32_t(ms);
        d.summonGuardianAtCaster = true;
        d.summonGuardianDist = dist;
        d.summonGuardianAngle = 0.f;
        d.summonGuardianCount = uint8_t(count);
        return true;
    }
    // Summon Gargoyle: the summon at TARGET_DEST_CASTER_FRONT_LEFT (its
    // radius), SummonProperties 209 (SUMMON_CATEGORY_ALLY, SUMMON_TYPE_MINION),
    // the PERIODIC_DUMMY marker at the explicit enemy (npc_pet_dk_ebon_gargoyle
    // reads it to pick its victim) and the TRIGGER_SPELL of 61777 (the dismiss
    // button's aura) at the caster.
    if (d.id == kLocalSummonGargoyleSpell && u(0) == d.id && t.summons && t.radii) {
        const auto props = Tables::lookup(t.summonIndex, u(113));
        if (props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 1 || t.summons->getUInt32(uint32_t(props), 3) != 7) return false;
        if (u(71) != kSourceEffectSummon || u(86) != 44 || u(89) || u(116) || u(110) != kLocalGargoyleEntry || u(74) != 1) return false;
        if (u(72) != kSourceEffectApplyAura || u(96) != 226 || u(87) != 6 || u(117)) return false;
        if (u(73) != 64 || u(88) != 1 || !u(118)) return false;
        const auto radiusRow = Tables::lookup(t.radiusIndex, u(92));
        const float dist = radiusRow < 0 ? -1.f : t.radii->getFloat(uint32_t(radiusRow), 1);
        if (!std::isfinite(dist) || dist <= 0.f || dist > 40.f) return false;
        const auto duration = Tables::lookup(t.durationIndex, u(40));
        if (duration < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
        if (ms <= 0 || ms > 600000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
        d.summonPetEntry = kLocalGargoyleEntry;
        d.summonPetKind = uint8_t(LocalPetKind::Guardian);
        d.summonPetEffectSlot = 0;
        d.summonPetDurationMs = uint32_t(ms);
        d.summonGuardianAtTarget = true;
        d.summonGuardianDist = dist;
        d.summonGuardianAngle = 0.7853982f; // TARGET_DIR_FRONT_LEFT
        return true;
    }
    if (d.id != 34433 || u(0) != d.id || !t.summons) return false;
    const auto props = Tables::lookup(t.summonIndex, u(113));
    if (props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 2 || t.summons->getUInt32(uint32_t(props), 3) != 1) return false;
    if (u(71) != kSourceEffectSummon || u(86) != 53 || u(89) || u(92) || u(116) || u(110) != kLocalShadowfiendEntry) return false;
    if (u(72) != 64 || u(87) != 1 || u(90) || u(117) != 41967 || Tables::lookup(t.spellIndex, u(117)) >= 0 || u(73)) return false;
    const auto duration = Tables::lookup(t.durationIndex, u(40));
    if (duration < 0) return false;
    const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
    if (ms <= 0 || ms > 600000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
    d.summonPetEntry = kLocalShadowfiendEntry;
    d.summonPetKind = uint8_t(LocalPetKind::Guardian);
    d.summonPetEffectSlot = 0;
    d.summonPetDurationMs = uint32_t(ms);
    d.summonGuardianAtTarget = true;
    return true;
}

/// 4.240 an item's guardian (Summon Mechanical Yeti, Tracking Hound):
/// Spell::EffectSummonType of one SPELL_EFFECT_SUMMON at TARGET_DEST_CASTER_SUMMON
/// whose SummonProperties row is SUMMON_CATEGORY_ALLY / SUMMON_TYPE_GUARDIAN
/// (Spell::SummonGuardian: one guardian takes the destination exactly), timed
/// by the record's finite duration. 4.241 the destination is
/// SelectImplicitCasterDestTargets': PET_FOLLOW_DIST at the front left for
/// TARGET_DEST_CASTER_SUMMON, the effect radius ahead for TARGET_DEST_CASTER_FRONT
/// (Plant Thornling, the Stone Statues), the caster's combat reach at least,
/// short of the first collision.
template <class Tables>
inline bool decodeClientItemGuardianSummon(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    if (!d.itemSpell || u(0) != d.id || !t.summons) return false;
    // the one effect may stand in any slot (the boar figurines' SUMMON in effect 1, effect 0 empty).
    uint32_t e = 0;
    if (!u(71 + e) && u(72) && !u(73)) e = 1;
    else if (!u(71 + e) && !u(72) && u(73)) e = 2;
    // TARGET_DEST_CASTER 18 too: SelectImplicitCasterDestTargets leaves the caster's own position.
    if (u(71 + e) != kSourceEffectSummon || (e != 1 && u(72)) || (e != 2 && u(73)) || (e && u(71)) || (u(86 + e) != 32 && u(86 + e) != 47 && u(86 + e) != 18 && u(86 + e) != 73) || u(89 + e) || u(116 + e) || !u(110 + e)) return false;
    float dist = 1.f, angle = 0.7853982f; // PET_FOLLOW_DIST, TARGET_DIR_FRONT_LEFT (a radius on TARGET_DEST_CASTER_SUMMON is not read)
    const bool exact = u(86 + e) == 18;
    if (exact) { dist = 0.f; angle = 0.f; }
    if (u(86 + e) == 47 || u(86 + e) == 73) {
        const auto radiusRow = Tables::lookup(t.radiusIndex, u(92 + e));
        dist = radiusRow < 0 || !t.radii ? 0.f : t.radii->getFloat(uint32_t(radiusRow), 1);
        // P13 TARGET_DEST_CASTER_RANDOM (73): the combat reach plus a random share of the rest of the radius, a random
        // direction (SelectImplicitCasterDestTargets; the Argent Knight 54307's 50 yd).
        if (!std::isfinite(dist) || dist < 0.f || dist > (u(86 + e) == 73 ? 100.f : 40.f)) return false;
        angle = 0.f;
    }
    // one summon (Spell::EffectSummonType's numSummons; SummonProperties 121 is not in its count list); 4.1902 a row of
    // the count list takes the effect value, a fixed one here (DieSides 1: Unyielding Knights' two).
    const bool counted = localSummonPropertiesCountFromValue(u(113 + e));
    const int32_t value = int32_t(u(80 + e)) + int32_t(u(74 + e));
    // (a value of 0 summons one: numSummons = damage > 0 ? damage : 1 - the boar figurines)
    // P13 a row outside the count list summons one whatever the value: SummonGuardian reads no damage (numGuardians 1,
    // SpellEffects.cpp's numSummons default) - the Winterfin First Responder's 61 (48739).
    if (counted && (u(74 + e) > 1 || value < 0 || value > 5)) return false;
    if (u(34) || u(36)) return false;
    const auto props = Tables::lookup(t.summonIndex, u(113 + e));
    // SUMMON_PROP_FLAG 512 under SUMMON_CATEGORY_ALLY is SummonGuardian as well - the same as SUMMON_TYPE_GUARDIAN's
    // own case (the Val'kyr's SummonProperties 2909); only the inert SUMMON_TYPE_NONE below keeps it out.
    if (props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 1 ||
        ((t.summons->getUInt32(uint32_t(props), 5) & 512u) && t.summons->getUInt32(uint32_t(props), 3) != 2)) return false;
    // SUMMON_TYPE_NONE (the Battle Standards, SummonProperties 121): the
    // default branch's plain TempSummon at the destination. The standards carry
    // no AIName, no ScriptName and no CREATURE_FLAG_EXTRA_TRIGGER, so the
    // reference's NullCreatureAI neither moves nor fights, and TriggerAI never
    // casts their creature_template_spell aura: the summon stands there inert.
    const uint32_t summonType = t.summons->getUInt32(uint32_t(props), 3);
    const bool stationary = summonType == 0 && u(86 + e) == 47;
    if (summonType != 2 && !stationary) return false;
    const auto duration = Tables::lookup(t.durationIndex, u(40));
    if (duration < 0) return false;
    int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
    // P4 / P13 an endless guardian (SpellDuration -1) whose own AI despawns it (localItemGuardianScript's endless rows):
    // its lifetime is the script's despawn.
    const auto* endless = localItemGuardianScript(u(110 + e));
    const bool endlessScripted = endless && endless->endless && endless->despawnMs && ms == -1 && t.durations->getInt32(uint32_t(duration), 3) == -1;
    if (endlessScripted) ms = int32_t(endless->despawnMs);
    else if (ms <= 0 || ms > 3600000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
    // a scripted guardian's spell (npc_pet_gen_valkyr_guardian's Smite): SCHOOL_DAMAGE at the victim, and the
    // caster's HEAL_PCT the SpellScript turns into the share of the damage.
    if (const auto* script = localItemGuardianScript(u(110 + e)); script && script->spell) {
        const auto spell = Tables::lookup(t.spellIndex, script->spell);
        if (spell < 0) return false;
        const auto v = [&](uint32_t c) { return t.spells->getUInt32(uint32_t(spell), c); };
        const auto rangeRow = t.ranges ? Tables::lookup(t.rangeIndex, v(46)) : -1;
        const float range = rangeRow >= 0 ? t.ranges->getFloat(uint32_t(rangeRow), 3) : 0.f;
        const auto castRow = t.casts ? Tables::lookup(t.castIndex, v(28)) : -1;
        const int32_t castMs = castRow >= 0 ? t.casts->getInt32(uint32_t(castRow), 1) : -1;
        if (v(71) != 2 || v(86) != 6 || v(89) || v(74) < 1 || v(72) != 136 || v(87) != 1 || v(73) || castMs != 0 ||
            !std::isfinite(range) || range <= 0.f || range > 100.f || !v(225) || v(225) > 127) return false;
        d.guardianSmiteSpell = script->spell; d.guardianSmiteSchool = uint8_t(v(225)); d.guardianSmiteHealPct = script->casterHealPct;
        d.guardianBlastMin = v(80) + 1; d.guardianBlastMax = v(80) + v(74); d.guardianBlastRange = range;
    }
    if (counted && value > 1) d.summonGuardianCount = uint8_t(value);
    d.summonGuardianEndless = endlessScripted;
    d.summonGuardianExact = exact;
    d.summonGuardianStationary = stationary;
    d.summonPetEntry = u(110 + e);
    d.summonPetKind = uint8_t(LocalPetKind::Guardian);
    d.summonPetEffectSlot = uint8_t(e);
    d.summonPetDurationMs = uint32_t(ms);
    d.summonGuardianAtCaster = true;
    d.summonGuardianDist = dist;
    d.summonGuardianAngle = angle;
    d.summonGuardianRandom = u(86 + e) == 73;
    return true;
}

/// 4.1209 a companion's spell (the vanity pets an item teaches): SPELL_EFFECT_SUMMON
/// alone of one creature at TARGET_DEST_CASTER_SUMMON (or _RANDOM) under a SUMMON_TYPE_MINIPET
/// SummonProperties row, without a duration. Spell::EffectSummonType's MINIPET case
/// summons it at the caster's near point (MINI_PET_SUMMON_ANGLE), immune to all,
/// passive, following its owner at PET_FOLLOW_DIST and MINI_PET_FOLLOW_ANGLE.
template <class Tables>
inline bool decodeClientCompanion(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    if (d.itemSpell || u(0) != d.id || !t.summons) return false;
    // (TARGET_DEST_CASTER_RANDOM 73 alike: the MINIPET case relocates the summon to the caster's near point)
    // or beside it one TRIGGER_SPELL at the caster whose spell plays music there: SPELL_EFFECT_PLAY_MUSIC (131)
    // at the caster and at most an unscripted DUMMY aura on it (Sen'jin Fetish 63712's 49963, the Jungle Madness
    // music) - Spell::EffectPlayMusic sends SMSG_PLAY_MUSIC to its target player.
    uint32_t music = 0;
    if (u(72) == 64 && u(87) == 1 && !u(90) && !u(73) && u(117) && Tables::lookup(t.spellIndex, u(117)) >= 0) {
        const auto child = uint32_t(Tables::lookup(t.spellIndex, u(117)));
        const auto c = [&](uint32_t col) { return t.spells->getUInt32(child, col); };
        const bool dummy = !c(72) || (c(72) == 6 && c(96) == 4 && c(87) == 1 && !c(90) && !c(117));
        if (c(71) == 131 && c(86) == 1 && !c(89) && c(110) && dummy && !c(73) && !c(116) && !c(34) && !c(36)) music = c(110);
        if (!music) return false;
    } else if (u(72) || u(73)) return false;
    if (u(71) != kSourceEffectSummon || (u(86) != 32 && u(86) != 73) || u(89) || u(116) || !u(110)) return false;
    if (u(34) || u(36)) return false; // (the MINIPET case summons one, whatever the effect's amount)
    const auto props = Tables::lookup(t.summonIndex, u(113));
    if (props < 0 || t.summons->getUInt32(uint32_t(props), 3) != 5) return false; // SUMMON_TYPE_MINIPET
    if (u(40)) {
        const auto duration = Tables::lookup(t.durationIndex, u(40));
        if (duration < 0 || t.durations->getInt32(uint32_t(duration), 1) >= 0) return false; // only the endless one
    }
    d.companionEntry = u(110);
    d.companionMusic = music;
    return true;
}

/// 4.341 Anti-Magic Zone (51052): SPELL_EFFECT_SUMMON of NPC 28306 at
/// TARGET_DEST_CASTER (SummonProperties 121: SUMMON_CATEGORY_ALLY, no type -
/// a plain TempSummon) for the spell's duration; the creature
/// (creature_template_spell slot 0) casts 50461 on itself: an
/// APPLY_AREA_AURA_PARTY of SCHOOL_ABSORB on the magic schools at its radius.
/// spell_dk_anti_magic_zone: each application absorbs its EFFECT_0 CalcValue
/// percent of a hit, its amount 51052's EFFECT_0 CalcValue plus twice the
/// owner's attack power. The zone creature itself is not spawned here (it is
/// not selectable and does nothing else); the realm keeps its position, owner,
/// lifetime and amount.
template <class Tables>
inline bool decodeClientAntiMagicZone(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    if (d.id != kLocalAntiMagicZoneSpell || u(0) != d.id || !t.summons || !t.radii) return false;
    const auto props = Tables::lookup(t.summonIndex, u(113));
    if (props < 0 || t.summons->getUInt32(uint32_t(props), 1) != 1 || t.summons->getUInt32(uint32_t(props), 3) != 0) return false;
    if (u(71) != kSourceEffectSummon || u(86) != 18 || u(89) || u(116) || u(110) != kLocalAntiMagicZoneEntry || u(72) || u(73)) return false;
    const int32_t base = int32_t(u(80)) + (int32_t(u(74)) == 1 ? 1 : 0);
    if (int32_t(u(74)) > 1 || base <= 0 || base > 1000000) return false;
    const auto aura = Tables::lookup(t.spellIndex, kLocalAntiMagicZoneAuraSpell);
    if (aura < 0) return false;
    const auto a = [&](uint32_t c) { return t.spells->getUInt32(uint32_t(aura), c); };
    if (a(71) != 35 || a(95) != 69 || a(110) != 126 || a(86) != 1 || a(89) || a(72) || a(73) || a(116)) return false;
    const int32_t pct = int32_t(a(80)) + (int32_t(a(74)) == 1 ? 1 : 0);
    if (int32_t(a(74)) > 1 || pct <= 0 || pct > 100) return false;
    const auto radiusRow = Tables::lookup(t.radiusIndex, a(92));
    const float radius = radiusRow < 0 ? -1.f : t.radii->getFloat(uint32_t(radiusRow), 1);
    if (!std::isfinite(radius) || radius <= 0.f || radius > 100.f) return false;
    const auto duration = Tables::lookup(t.durationIndex, u(40));
    if (duration < 0) return false;
    const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
    if (ms <= 0 || ms > 600000 || t.durations->getInt32(uint32_t(duration), 3) != ms) return false;
    d.antiMagicZoneAura = kLocalAntiMagicZoneAuraSpell;
    d.antiMagicZoneBase = uint32_t(base);
    d.antiMagicZonePct = uint8_t(pct);
    d.antiMagicZoneRadius = radius;
    d.durationMs = uint32_t(ms);
    return true;
}

/// 4.117 Raise Dead (46584, spell_dk_raise_dead): no EFFECT_0, EFFECT_1
/// SCRIPT_EFFECT at TARGET_DEST_CASTER + TARGET_UNIT_DEST_AREA_ENTRY (the corpse
/// search) whose value names the guardian spell, EFFECT_2 DUMMY at the caster
/// whose value names Master of Ghouls' pet spell. The guardian spell (46585)
/// is one SUMMON of the Risen Ghoul with SummonProperties type GUARDIAN and a
/// timed duration; SPELL_DK_RAISE_DEAD_USE_REAGENT (48289) carries the reagent.
template <class Tables>
inline bool decodeClientRaiseDead(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    if (d.id != kLocalRaiseDeadSpell || u(0) != d.id || !t.summons || !t.radii) return false;
    if (u(71) || u(72) != 77 || u(87) != 18 || u(90) != 8 || u(116) || u(117) || u(118)) return false;
    if (u(73) != 3 || u(88) != 1 || u(91) || !(u(4) & 0x02000000u)) return false;
    const auto radiusRow = Tables::lookup(t.radiusIndex, u(93));
    if (radiusRow < 0) return false;
    const float radius = t.radii->getFloat(uint32_t(radiusRow), 1);
    if (!std::isfinite(radius) || radius <= 0.f || radius > 100.f) return false;
    const uint32_t guardian = uint32_t(int32_t(u(81)) + (u(75) == 1 ? 1 : 0));
    const auto g = Tables::lookup(t.spellIndex, guardian);
    if (g < 0) return false;
    const auto v = [&](uint32_t c) { return t.spells->getUInt32(uint32_t(g), c); };
    if (v(71) != kSourceEffectSummon || v(110) != kLocalRisenGhoulEntry || v(72) || v(73)) return false;
    const auto props = Tables::lookup(t.summonIndex, v(113));
    if (props < 0 || t.summons->getUInt32(uint32_t(props), 3) != 2) return false;
    const auto duration = Tables::lookup(t.durationIndex, v(40));
    if (duration < 0) return false;
    const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
    if (ms <= 0 || ms > 600000) return false;
    const auto r = Tables::lookup(t.spellIndex, 48289u);
    if (r < 0) return false;
    const uint32_t reagent = t.spells->getUInt32(uint32_t(r), 52), count = t.spells->getUInt32(uint32_t(r), 60);
    if (!reagent || !count || count > 20 || t.spells->getUInt32(uint32_t(r), 53)) return false;
    d.raiseDeadGhoulEntry = kLocalRisenGhoulEntry;
    d.raiseDeadDurationMs = uint32_t(ms);
    d.raiseDeadRadius = radius;
    d.raiseDeadReagent = reagent;
    d.raiseDeadReagentCount = uint8_t(count);
    return true;
}

/// 4.1110 Raise Ally (61999, spell_dk_raise_ally): EFFECT_0 DUMMY at TARGET_UNIT_TARGET_RAID whose value names
/// the spell the dead ally casts on itself (46619), EFFECT_1 a SCRIPT_EFFECT nothing reads. 46619 is one SUMMON of
/// the Risen Ally (30230) at the ally, timed, beside the DUMMY aura whose removal unsummons the ghoul
/// (spell_dk_raise_ally_trigger); the ally possesses it.
template <class Tables>
inline bool decodeClientRaiseAlly(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    if (d.id != kLocalRaiseAllySpell || u(0) != d.id || !t.summons) return false;
    if (u(71) != 3 || u(86) != 57 || u(89) || u(72) != 77 || u(73) || u(116) || u(117) || u(118)) return false;
    const uint32_t child = uint32_t(int32_t(u(80)) + (u(74) == 1 ? 1 : 0));
    const auto g = Tables::lookup(t.spellIndex, child);
    if (g < 0) return false;
    const auto v = [&](uint32_t c) { return t.spells->getUInt32(uint32_t(g), c); };
    if (v(71) != kSourceEffectSummon || v(110) != kLocalRaiseAllyGhoulEntry || v(86) != 18 || v(72) != 6 || v(96) != 4 || v(87) != 1 || v(73)) return false;
    if (Tables::lookup(t.summonIndex, v(113)) < 0) return false;
    const auto duration = Tables::lookup(t.durationIndex, v(40));
    if (duration < 0) return false;
    const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
    if (ms <= 0 || ms > 600000) return false;
    d.raiseAllyEntry = kLocalRaiseAllyGhoulEntry;
    d.raiseAllyDurationMs = uint32_t(ms);
    d.raiseAllyAura = child;
    return true;
}

/// 4.122 the hunter's pet spells. Call Pet (883): SUMMON_PET of MiscValue 0 at
/// TARGET_DEST_CASTER_SUMMON - Pet::GetLoadPetInfo's current (else the first
/// unslotted) pet. Dismiss Pet (2641): POWER_DRAIN of POWER_HAPPINESS at the pet,
/// DISMISS_PET (Pet::Remove(PET_SAVE_NOT_IN_SLOT)) and a TRIGGER_SPELL of 47531,
/// a server-side row without an effect. Revive Pet (982): RESURRECT_PET of a
/// health percentage and a DUMMY on the caster nothing reads.
template <class Tables>
inline bool decodeClientHunterPetSpell(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    const auto value = [&](uint32_t k) { return u(74 + k) <= 1 ? int32_t(u(80 + k)) + int32_t(u(74 + k)) : -1; };
    if (u(0) != d.id) return false;
    if (d.id == kLocalCallPetSpell) {
        if (u(71) != kSourceEffectSummonPet || u(110) || u(86) != kSourceTargetDestCasterSummon || u(89) || u(72) || u(73)) return false;
        d.hunterPetAction = 1;
        return true;
    }
    if (d.id == kLocalDismissPetSpell) {
        if (u(71) != 8 || u(86) != 5 || u(110) != 4 || u(72) != 102 || u(87) != 5 || u(73) != 64 || u(118) != 47531 ||
            Tables::lookup(t.spellIndex, 47531u) >= 0) return false;
        const int32_t drain = value(0);
        if (drain <= 0 || drain > int32_t(kLocalPetHappinessMax)) return false;
        d.hunterPetAction = 2;
        d.hunterPetHappinessDrain = uint32_t(drain);
        return true;
    }
    // Feed Pet (6991): FEED_PET at the explicit item (TARGET_FLAG_ITEM)
    // triggering 1539 Feed Pet Effect - PERIODIC_ENERGIZE of POWER_HAPPINESS at
    // the pet whose amount is the food's benefit (CastCustomSpell) - and a
    // TRIGGER_SPELL of 51284, a visual DUMMY at the pet.
    if (d.id == kLocalFeedPetSpell) {
        if (u(71) != 101 || u(86) != 1 || u(16) != 16 || u(72) != 64 || u(87) != 5 || u(117) != 51284 || u(73)) return false;
        const auto c = Tables::lookup(t.spellIndex, u(116));
        if (c < 0) return false;
        const auto v = [&](uint32_t col) { return t.spells->getUInt32(uint32_t(c), col); };
        if (v(71) != 6 || v(95) != 24 || v(110) != 4 || v(86) != 5 || v(72) || v(73) || !v(98)) return false;
        const auto duration = Tables::lookup(t.durationIndex, v(40));
        if (duration < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
        if (ms <= 0 || ms > 60000 || uint32_t(ms) < v(98)) return false;
        d.hunterPetAction = 4;
        d.hunterPetFeedSpell = u(116);
        d.hunterPetFeedIntervalMs = v(98);
        d.hunterPetFeedDurationMs = uint32_t(ms);
        return true;
    }
    // Kill Command (34026): a DUMMY aura on the hunter whose apply
    // (AuraEffect::HandleAuraDummy) casts 34027 and stacks 58914 on the pet.
    if (d.id == kLocalKillCommandSpell) {
        if (u(71) != 6 || u(95) != 4 || u(86) != 1 || u(72) || u(73)) return false;
        d.hunterPetAction = 5;
        return true;
    }
    // Intimidation (19577, spell_hun_intimidation): PROC_TRIGGER_SPELL on
    // the pet (its next non-positive melee hit, one charge) of 24394 - THREAT and
    // a MOD_STUN at the victim - beside a SCRIPT_EFFECT nothing reads.
    if (d.id == 19577) {
        if (u(71) != 6 || u(95) != 42 || u(86) != 5 || u(72) != 77 || u(87) != 5 || u(73)) return false;
        const auto c = Tables::lookup(t.spellIndex, u(116));
        if (c < 0) return false;
        const auto v = [&](uint32_t col) { return t.spells->getUInt32(uint32_t(c), col); };
        if (v(71) != 63 || v(86) != 6 || v(72) != 6 || v(96) != 12 || v(87) != 6 || v(73)) return false;
        const auto duration = Tables::lookup(t.durationIndex, v(40));
        if (duration < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
        if (ms <= 0 || ms > 60000) return false;
        const auto aura = Tables::lookup(t.durationIndex, u(40));
        if (aura < 0) return false;
        const int32_t auraMs = t.durations->getInt32(uint32_t(aura), 1);
        if (auraMs <= 0 || auraMs > 600000) return false;
        d.hunterPetAction = 6;
        d.hunterPetAuraMs = uint32_t(auraMs);
        d.hunterPetEffectSpell = u(116);
        d.hunterPetEffectMs = uint32_t(ms);
        d.hunterPetEffectValue = int32_t(v(80)) + int32_t(v(74));
        return true;
    }
    // Bestial Wrath (19574): on the pet, MOD_SCALE, MOD_DAMAGE_PERCENT_DONE
    // of every school and a MECHANIC_IMMUNITY (spell_hun_bestial_wrath: a living pet).
    if (d.id == 19574) {
        if (u(72) != 6 || u(96) != 79 || u(87) != 5 || u(111) != 127 || u(71) != 6 || u(86) != 5 || u(73) != 6 || u(88) != 5) return false;
        const auto duration = Tables::lookup(t.durationIndex, u(40));
        if (duration < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(duration), 1);
        const int32_t pct = int32_t(u(81)) + int32_t(u(75));
        if (ms <= 0 || ms > 60000 || pct <= 0 || pct > 500) return false;
        d.hunterPetAction = 7;
        d.hunterPetEffectMs = uint32_t(ms);
        d.hunterPetEffectValue = pct;
        return true;
    }
    // Beast Lore (1462): SPELL_AURA_EMPATHY at the beast - the client's
    // creature details, nothing the server reads. Call Stabled Pet (62757):
    // SPELL_AURA_OPEN_STABLE on the hunter for the aura's duration.
    if (d.id == 1462) {
        if (u(71) != 6 || u(95) != 121 || u(86) != 25 || u(72) || u(73)) return false;
        d.hunterPetAction = 8;
        return true;
    }
    if (d.id == 62757) {
        if (u(71) != 6 || u(95) != 292 || u(86) != 1 || u(72) || u(73)) return false;
        const auto aura = Tables::lookup(t.durationIndex, u(40));
        if (aura < 0) return false;
        const int32_t ms = t.durations->getInt32(uint32_t(aura), 1);
        if (ms <= 0 || ms > 600000) return false;
        d.hunterPetAction = 9;
        d.hunterPetAuraMs = uint32_t(ms);
        return true;
    }
    if (d.id == kLocalRevivePetSpell) {
        if (u(71) != 109 || u(72) != 6 || u(96) != 4 || u(87) != 1 || u(73)) return false;
        const int32_t pct = value(0);
        if (pct <= 0 || pct > 100) return false;
        d.hunterPetAction = 3;
        d.hunterPetRevivePct = uint8_t(pct);
        return true;
    }
    return false;
}

/// 4.121 Corpse Explosion (-49158): EFFECT_0 DUMMY at TARGET_UNIT_TARGET_ANY (its
/// value the damage), EFFECT_1 DUMMY at TARGET_DEST_TARGET_ANY + TARGET_UNIT_DEST_
/// AREA_ENTRY (the corpse search) whose value names the damage spell: 50444, one
/// SCHOOL_DAMAGE at TARGET_DEST_TARGET_ANY + TARGET_UNIT_DEST_AREA_ENEMY.
template <class Tables>
inline bool decodeClientCorpseExplosion(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    if (u(208) != 15 || u(71) != 3 || u(86) != 25 || u(89) || u(72) != 3 || u(87) != 63 || u(90) != 8 || u(73) || !t.radii) return false;
    const uint32_t damageSpell = uint32_t(int32_t(u(81)) + (u(75) == 1 ? 1 : 0));
    if (damageSpell != 50444) return false;
    const int32_t value = int32_t(u(80)) + (u(74) == 1 ? 1 : 0);
    const auto g = Tables::lookup(t.spellIndex, damageSpell);
    const auto searchRow = Tables::lookup(t.radiusIndex, u(93));
    if (value <= 0 || value > 100000 || g < 0 || searchRow < 0) return false;
    const auto v = [&](uint32_t c) { return t.spells->getUInt32(uint32_t(g), c); };
    if (v(71) != 2 || v(86) != 63 || v(89) != 16 || v(72) || v(73) || v(225) != 32) return false;
    const auto damageRow = Tables::lookup(t.radiusIndex, v(92));
    if (damageRow < 0) return false;
    const float search = t.radii->getFloat(uint32_t(searchRow), 1), area = t.radii->getFloat(uint32_t(damageRow), 1);
    if (!std::isfinite(search) || search <= 0.f || search > 50.f || !std::isfinite(area) || area <= 0.f || area > 50.f) return false;
    d.corpseExplosionDamage = uint32_t(value);
    d.corpseExplosionSpell = damageSpell;
    d.corpseExplosionSearchRadius = search;
    d.corpseExplosionDamageRadius = area;
    return true;
}

/// Decode the hunter's focus-energize proc and its internal child. `child` is
/// filled with the triggered energize so the second import pass can admit it.
template <class Tables>
inline bool decodeClientGoForTheThroat(const Tables& t, uint32_t row, LocalSpellDefinition& d,
                                       LocalSpellDefinition* child = nullptr) {
    // Talent.dbc supplies the rank and the legal route; rank one is 34950 and
    // rank two 34954. Hunter is class 3, so TalentTab.dbc gives class mask 4.
    if (d.talentId != kSourceGoForTheThroatTalentId || d.talentRank < 1 || d.talentRank > 2) return false;
    if (d.id != (d.talentRank == 1 ? 34950u : 34954u) || d.allowableClasses != (1u << 2)) return false;
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    if (u(0) != d.id) return false;
    const auto childId = u(116);
    if (!childId || childId == d.id) return false;
    // The client's own word is DONE_RANGED_AUTO_ATTACK | DONE_SPELL_RANGED_DMG_CLASS
    // | DONE_PERIODIC. Both ranged done bits have to be present, and nothing
    // outside that word is a reviewed event for this talent.
    const auto procFlags = u(spell335::ProcFlags);
    if ((procFlags & kSourceProcFlagsRangedDone) != kSourceProcFlagsRangedDone ||
        (procFlags & ~(kSourceProcFlagsRangedDone | kSourceProcFlagsDonePeriodic)))
        return false;
    // One aura effect only: a proc trigger at the caster with a one-sided die
    // range, no per-level scaling, no charges, no cost, no cooldown and no
    // second or third effect. The base points of that aura are -1, an amount of
    // zero: this talent's parent carries no focus of its own.
    if (!matchesClientSourceColumns(t, row,
        {{4, 464u}, {7, 67108864u}, {28, 1u}, {spell335::ProcFlags, procFlags}, {35, 100u},
         {46, 1u}, {68, 4294967295u}, {71, kSourceEffectApplyAura}, {74, 1u},
         {80, 4294967295u}, {86, kSourceTargetUnitCaster}, {95, kSourceAuraProcTriggerSpell},
         {116, childId}, {122, 2048u}, {125, 32u}, {208, 9u},
         {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}, {225, 1u},
         {231, 1065353216u}}))
        return false;
    const auto childRow = Tables::lookup(t.spellIndex, childId);
    if (childRow < 0 || t.spells->getUInt32(uint32_t(childRow), 0) != childId) return false;
    const auto ci = [&](uint32_t c) { return t.spells->getInt32(uint32_t(childRow), c); };
    // The focus granted is the child energize's own base amount - the parent
    // aura has none - and it is read here, never written into this build. DBC
    // base points encode one less than the minimum.
    const auto childBase = ci(80);
    if (childBase < 0) return false;
    const uint32_t amount = uint32_t(childBase) + 1;
    if (amount > kLocalPetMaxFocus) return false;
    // The child is a single focus energize aimed at the caster's pet, with no
    // proc family, charges, duration, cost, cooldown or trigger of its own. The
    // amount column is echoed back so the rest of the row is still pinned.
    if (!matchesClientSourceColumns(t, uint32_t(childRow),
        {{5, 1024u}, {28, 1u}, {35, 101u}, {46, 1u}, {68, 4294967295u},
         {71, kSourceEffectEnergize}, {74, 1u}, {80, uint32_t(childBase)},
         {86, kSourceTargetUnitPet}, {110, uint32_t(kSourcePowerFocus)},
         {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}, {225, 1u},
         {230, 1065353216u}, {231, 1065353216u}}))
        return false;
    // Both rows are instant and self-ranged, and neither carries a duration.
    const auto cast = Tables::lookup(t.castIndex, u(28));
    const auto self = Tables::lookup(t.rangeIndex, u(46));
    if (cast < 0 || self < 0 || t.casts->getInt32(cast, 1) || t.casts->getInt32(cast, 2) ||
        t.ranges->getFloat(self, 1) != 0 || t.ranges->getFloat(self, 2) != 0 ||
        t.ranges->getFloat(self, 3) != 0 || t.ranges->getFloat(self, 4) != 0 ||
        t.ranges->getUInt32(self, 5))
        return false;
    LocalProcDefinition proc;
    proc.effect = LocalProcEffect::RestorePetPower;
    proc.spellId = childId;
    // The reviewed recipients are the ranged done events; the source's periodic
    // bit is excluded rather than run without its EffectSpellClassMask.
    proc.flags = procFlags & kSourceProcFlagsRangedDone;
    proc.chance = uint8_t(std::min(100u, u(spell335::ProcChance) ? u(spell335::ProcChance) : 100u));
    proc.amount = amount;
    proc.resourceType = kSourcePowerFocus;
    proc.recipient = uint8_t(LocalProcRecipient::OwnedPet);
    proc.schoolMask = d.schoolMask ? d.schoolMask : 1;
    // Reference spell_proc row for this family selects critical results only.
    proc.hitMask = LocalProcHitCritical;
    proc.spellTypeMask = 7;
    proc.phaseMask = LocalProcPhaseHit;
    d.proc = proc;
    d.passive = true;
    d.buffSelfOnly = true;
    d.unsupportedReason.clear();
    if (child) {
        LocalSpellDefinition leaf;
        leaf.id = childId;
        leaf.clientSpell = true;
        leaf.triggeredOnly = true;
        leaf.allowableClasses = d.allowableClasses;
        leaf.procParentTalentId = d.talentId;
        leaf.resourceType = 255;
        leaf.range = 0;
        leaf.schoolMask = proc.schoolMask;
        leaf.baseLevel = 1;
        leaf.buffSelfOnly = true;
        leaf.name = t.spells->getString(uint32_t(childRow), 136);
        leaf.iconId = t.spells->getUInt32(uint32_t(childRow), 133);
        *child = std::move(leaf);
    }
    return true;
}
}
