#pragma once
#include "game/local_area_aura.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_pet_import.hpp"
#include "game/local_spell_columns.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

// P03/D2 source decoding for the raid area aura.
//
// Exactly one shape is admitted, and it is the one the audit reviewed in
// the source audit section 4.4:
//
//   SPELL_EFFECT_APPLY_AREA_AURA_RAID (65, SharedDefines.h:831) on every carried
//   effect, Targets::TARGET_UNIT_CASTER (1) with no secondary target, one shared
//   SpellRadius.dbc record that does not scale with level, a SpellDuration.dbc
//   record of -1 (indefinite), and a caster that is a player class.
//
// That is the 58-effect-slot / 39-spell shape of section 4.1. Inside it the only
// aura types this ruleset can honestly run are 15 SPELL_AURA_DAMAGE_SHIELD
// (SpellAuraDefines.h:78, already implemented as LocalProcEffect::MeleeDamageShield)
// and 22 SPELL_AURA_MOD_RESISTANCE (already decoded as d.buffArmor). Every other
// aura type of an admitted spell is carried ONLY as the reference's zero-amount
// marker - EffectBasePoints of -1, which SpellEffectInfo::CalcValue turns into an
// amount of zero (SpellInfo.cpp:409-448) - and a non-zero one rejects the whole
// spell rather than inventing a stat system. Carrying a marker in the effect mask
// is not a claim that its aura type is implemented; section 2.8 records exactly
// what auras 79 and 193 do, which is nothing but group membership.
//
// Everything else stays rejected with its own reason, as section 4.4 requires:
// effect 27 SPELL_EFFECT_PERSISTENT_AREA_AURA (a DynObjAura with a world object
// this model does not own), effect 35 SPELL_EFFECT_APPLY_AREA_AURA_PARTY (sub-group
// semantics and channels), effects 119/128/129/143 (pet/friend/enemy/owner
// searches with no local analogue), effect 28 totem summons (a creature spawn,
// slot arbitration and despawn that P08 owns, whose group aura is a separate
// creature-cast spell), a radius that scales with level, the source- and
// destination-anchored targets 18/21/22, and DurationIndex 0, whose lifetime is
// the owner's rather than the aura's.
//
// Admission is additionally restricted by an all-columns pin to reviewed ranks,
// in the same way local_pet_import.hpp pins its five summon rows: the shape gate
// above states what the ruleset can run, and the pin states what has actually
// been read column by column. The seven Retribution Aura ranks were the first.
//
// adds the single-effect rows of the same raid shape whose aura types now
// have local behaviour, each pinned column by column out of the player's own
// Spell.dbc (AzerothCore 4e80596 AuraEffect handlers):
//   Devotion Aura 1-10        aura 22 SPELL_AURA_MOD_RESISTANCE, EffectMiscValue 1
//                             (armor) - HandleAuraModResistance: TOTAL_VALUE;
//   Shadow / Frost / Fire Resistance Aura 1-5 and Aspect of the Wild 1-4
//                             aura 143 SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE -
//                             HandleAuraModResistanceExclusive: the highest
//                             exclusive amount of each school counts (BASE_VALUE).
// Improved Devotion Aura stays refused: its SPELLMOD_EFFECT1 / EFFECT2 modifiers
// would change the emitter's amount, which this ruleset computes without the
// caster's spell modifiers, so the talent keeps its honest rejection.
namespace wowee::game {

/// SharedDefines.h effect ids. SpellInfo.cpp:378-388 IsAreaAuraEffect lists
/// 35, 65, 119, 128, 129 and 143; 27 is the DynObjAura producer.
inline constexpr uint32_t kSourceEffectPersistentAreaAura = 27;
inline constexpr uint32_t kSourceEffectApplyAreaAuraParty = 35;
inline constexpr uint32_t kSourceEffectApplyAreaAuraRaid = 65;
inline constexpr uint32_t kSourceEffectApplyAreaAuraPet = 119;
inline constexpr uint32_t kSourceEffectApplyAreaAuraFriend = 128;
inline constexpr uint32_t kSourceEffectApplyAreaAuraEnemy = 129;
inline constexpr uint32_t kSourceEffectApplyAreaAuraOwner = 143;
/// Targets, SharedDefines.h:1412-1432. These three anchor the search somewhere
/// other than the emitter and are rejected by name.
inline constexpr uint32_t kSourceTargetDestCaster = 18;
inline constexpr uint32_t kSourceTargetUnitTargetAlly = 21;
inline constexpr uint32_t kSourceTargetSrcCaster = 22;
/// SpellAuraDefines.h:78 and :85 - the only two types with local behaviour.
inline constexpr uint32_t kSourceAuraDamageShield = 15;
inline constexpr uint32_t kSourceAuraModResistance = 22;
/// SpellAuraDefines.h: SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE (143).
inline constexpr uint32_t kSourceAuraModResistanceExclusive = 143;
/// SpellFamilyNames::SPELLFAMILY_SHAMAN, the family every totem summon row of
/// audit section 4.3 belongs to.
inline constexpr uint32_t kSourceSpellFamilyShaman = 11;
/// The one area-aura profile this ruleset runs: Retribution Aura's caster-
/// anchored, fixed-radius, indefinite raid shape.
inline constexpr uint8_t kLocalAreaAuraProfileRetribution = 1;
/// 3.50 the further reviewed rows of that shape, one profile per family.
inline constexpr uint8_t kLocalAreaAuraProfileDevotion = 2;
inline constexpr uint8_t kLocalAreaAuraProfileResistance = 3;
inline constexpr uint8_t kLocalAreaAuraProfileAspectOfTheWild = 4;
/// 4.72 Concentration Aura: SPELL_AURA_REDUCE_PUSHBACK on every school.
inline constexpr uint8_t kLocalAreaAuraProfileConcentration = 6;
/// 4.79 Aspect of the Pack: SPELL_AURA_MOD_INCREASE_SPEED and the Dazed
/// PROC_TRIGGER_SPELL marker on every raid member in range.
inline constexpr uint8_t kLocalAreaAuraProfileAspectOfThePack = 7;
/// 4.99 Crusader Aura: SPELL_AURA_MOD_MOUNTED_SPEED_NOT_STACK (172) on every
/// raid member in range. Its two flight-speed effects (211 raid, 210 party)
/// only change MOVE_FLIGHT; the local realm has no flight (no flying mount
/// rank, no flight form), so they are not carried.
inline constexpr uint8_t kLocalAreaAuraProfileCrusader = 8;
/// 4.332 a raid aura with a radius per effect: Trueshot Aura's
/// MOD_RANGED_ATTACK_POWER_PCT (100 yd) and MOD_ATTACK_POWER_PCT (45 yd), one
/// amount on both effects.
inline constexpr uint8_t kLocalAreaAuraProfileTrueshot = 9;
inline constexpr uint32_t kSourceAuraModAttackPowerPct = 166;
inline constexpr uint32_t kSourceAuraModRangedAttackPowerPct = 167;
inline constexpr uint32_t kSourceAuraModSpellCritChance = 57;
inline constexpr uint32_t kSourceAuraModHealingPct = 118;
inline constexpr uint32_t kSourceAuraModMountedSpeedNotStack = 172;
inline constexpr uint32_t kSourceAuraModIncreaseSpeed = 31;
inline constexpr uint32_t kSourceAuraReducePushback = 149;
/// Player class bits of 3.3.5a: classes 1-9 and 11. Class 10 does not exist.
inline constexpr uint32_t kSourcePlayerClassMask = 0x5ffu;

/// One reviewed Retribution Aura rank, by the columns that legitimately differ
/// between the seven. 228 of the 234 columns are byte-identical across them
/// (audit section 1.1); the rest are pinned inline below. The damage-shield
/// amount is NOT normalised out of the record: it is pinned as the raw base
/// points the row carries and read back through CalcValue's DieSides rule.
struct ClientAreaAuraProfile {
    uint32_t id;         ///< Spell.dbc id
    uint32_t level;      ///< columns 38 and 39, baseLevel and spellLevel
    uint32_t basePoints; ///< column 80, EffectBasePoints[0]
    /// Column 112, EffectMiscValue[2] of the aura-193 marker. It is 127 on rank
    /// one and 0 on every later rank; the record is preserved, not tidied.
    uint32_t meleeSlowMisc;
};
inline constexpr ClientAreaAuraProfile kClientRetributionAuraProfiles[] = {
    {7294,  16,   9, 127},
    {10298, 26,  17, 0},
    {10299, 36,  26, 0},
    {10300, 46,  36, 0},
    {10301, 56,  47, 0},
    {27150, 66,  61, 0},
    {54043, 76, 111, 0},
};
inline const ClientAreaAuraProfile* clientRetributionAuraProfile(uint32_t id) {
    for (const auto& candidate : kClientRetributionAuraProfiles)
        if (candidate.id == id) return &candidate;
    return nullptr;
}

/// 3.50 one reviewed rank of the single-effect rows, by the columns that differ
/// between the ranks of its family: the levels (38, 39), the base points (80),
/// MaxLevel (37) and StartRecoveryCategory (205). Devotion Aura's MaxLevel runs
/// 9..69 and is 0 from rank 8; its rank 9 carries recovery category 38 where
/// every other rank carries 133 - the record is pinned as written.
struct ClientSingleAreaAuraProfile {
    uint32_t id;
    uint32_t level;
    uint32_t basePoints;
    uint32_t maxLevel;
    uint32_t recoveryCategory;
    /// EffectMiscValue[0]: 1 (armor) or the school mask of aura 143.
    uint32_t misc;
    /// StanceBarOrder (215): 3 / 4 / 5 on the three resistance auras.
    uint32_t stanceBarOrder;
    uint8_t profile;
};
inline constexpr ClientSingleAreaAuraProfile kClientSingleAreaAuraProfiles[] = {
    {465,    1,   54,  9, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {10290, 10,  159, 19, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {643,   20,  274, 29, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {10291, 30,  389, 39, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {1032,  40,  504, 49, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {10292, 50,  619, 59, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {10293, 60,  734, 69, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {27149, 70,  860,  0, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {48941, 74, 1014,  0,  38, 1, 0, kLocalAreaAuraProfileDevotion},
    {48942, 79, 1204,  0, 133, 1, 0, kLocalAreaAuraProfileDevotion},
    {19876, 28,   29, 0, 133, 32, 3, kLocalAreaAuraProfileResistance},
    {19895, 40,   44, 0, 133, 32, 3, kLocalAreaAuraProfileResistance},
    {19896, 52,   59, 0, 133, 32, 3, kLocalAreaAuraProfileResistance},
    {27151, 63,   69, 0, 133, 32, 3, kLocalAreaAuraProfileResistance},
    {48943, 76,  129, 0, 133, 32, 3, kLocalAreaAuraProfileResistance},
    {19888, 32,   29, 0, 133, 16, 4, kLocalAreaAuraProfileResistance},
    {19897, 44,   44, 0, 133, 16, 4, kLocalAreaAuraProfileResistance},
    {19898, 56,   59, 0, 133, 16, 4, kLocalAreaAuraProfileResistance},
    {27152, 68,   69, 0, 133, 16, 4, kLocalAreaAuraProfileResistance},
    {48945, 77,  129, 0, 133, 16, 4, kLocalAreaAuraProfileResistance},
    {19891, 36,   29, 0, 133,  4, 5, kLocalAreaAuraProfileResistance},
    {19899, 48,   44, 0, 133,  4, 5, kLocalAreaAuraProfileResistance},
    {19900, 60,   59, 0, 133,  4, 5, kLocalAreaAuraProfileResistance},
    {27153, 70,   69, 0, 133,  4, 5, kLocalAreaAuraProfileResistance},
    {48947, 78,  129, 0, 133,  4, 5, kLocalAreaAuraProfileResistance},
    {19746, 22,   34, 0, 133, 127, 2, kLocalAreaAuraProfileConcentration},
    {20043, 46,   44, 0,   0,  8, 0, kLocalAreaAuraProfileAspectOfTheWild},
    {20190, 56,   59, 0,   0,  8, 0, kLocalAreaAuraProfileAspectOfTheWild},
    {27045, 68,   69, 0,   0,  8, 0, kLocalAreaAuraProfileAspectOfTheWild},
    {49071, 76,  129, 0,   0,  8, 0, kLocalAreaAuraProfileAspectOfTheWild},
    {13159, 40,   29, 0,   0,  0, 0, kLocalAreaAuraProfileAspectOfThePack},
};
inline const ClientSingleAreaAuraProfile* clientSingleAreaAuraProfile(uint32_t id) {
    for (const auto& candidate : kClientSingleAreaAuraProfiles)
        if (candidate.id == id) return &candidate;
    return nullptr;
}
/// matchesClientSourceColumns over a list assembled at run time.
template <class Tables>
inline bool matchesClientSourceColumnList(const Tables& t, uint32_t row,
        const std::vector<std::pair<uint32_t, uint32_t>>& populated) {
    for (uint32_t col = 1; col < 234; ++col) {
        if (col >= 131 && col <= 203) continue;
        uint32_t expected = 0;
        for (const auto& [key, value] : populated) if (key == col) { expected = value; break; }
        if (t.spells->getUInt32(row, col) != expected) return false;
    }
    return true;
}
/// The columns of one reviewed single-effect row: those its family shares,
/// then the per-rank ones.
inline std::vector<std::pair<uint32_t, uint32_t>> clientSingleAreaAuraColumns(const ClientSingleAreaAuraProfile& p) {
    if (p.profile == kLocalAreaAuraProfileAspectOfThePack) {
        // the whole hunter row: family 9, SpellFamilyFlags[0] 0x200000
        // (SPELL_SPECIFIC_ASPECT), AuraInterruptFlags 0x20000, ProcFlags of the
        // direct damage-taken kinds at chance 100, radius record 23 on both
        // effects, the speed at effect 0 and Dazed's PROC_TRIGGER at effect 1.
        return {{1, 47u}, {4, 329728u}, {5, 131072u}, {7, 67108864u}, {8, 524288u}, {10, 67108864u}, {28, 1u}, {30, 1000u},
                {32, 131072u}, {34, 139944u}, {35, 100u}, {38, p.level}, {39, p.level}, {40, 21u}, {46, 1u}, {68, 4294967295u},
                {71, kSourceEffectApplyAreaAuraRaid}, {72, kSourceEffectApplyAreaAuraRaid}, {74, 1u}, {75, 1u},
                {80, p.basePoints}, {81, 4294967295u}, {86, kSourceTargetUnitCaster}, {87, kSourceTargetUnitCaster},
                {92, 23u}, {93, 23u}, {95, kSourceAuraModIncreaseSpeed}, {96, 42u}, {117, 15571u}, {208, 9u}, {209, 2097152u},
                {213, 1u}, {214, 1u}, {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}, {225, 8u}};
    }
    std::vector<std::pair<uint32_t, uint32_t>> c{
        {28, 1u}, {35, 101u}, {38, p.level}, {39, p.level}, {40, 21u}, {46, 1u}, {68, 4294967295u},
        {71, kSourceEffectApplyAreaAuraRaid}, {74, 1u}, {80, p.basePoints}, {86, kSourceTargetUnitCaster},
        {110, p.misc}, {213, 1u}, {214, 1u}, {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}};
    if (p.profile == kLocalAreaAuraProfileAspectOfTheWild) {
        // Hunter family 9, SpellFamilyFlags[1] 0x400000; Category 47 with its
        // one-second category recovery, nature school, radius record 10.
        c.insert(c.end(), {{1, 47u}, {4, 327680u}, {10, 67108864u}, {30, 1000u}, {92, 10u},
                           {95, kSourceAuraModResistanceExclusive}, {208, 9u}, {210, 4194304u},
                           {225, 8u}, {230, 1065353216u}});
        return c;
    }
    if (p.profile == kLocalAreaAuraProfileConcentration) {
        // the paladin shape with AttributesEx4 0x200000 (Devotion: 0x300000),
        // the empty effects' TargetA of 1, SpellFamilyFlags[0] 0x20000 and
        // StanceBarOrder 2.
        c.insert(c.end(), {{4, 151322624u}, {6, 17u}, {7, 1114112u}, {8, 2097152u}, {11, 4u}, {87, 1u}, {88, 1u}, {92, 23u},
                           {95, kSourceAuraReducePushback}, {205, p.recoveryCategory}, {206, 1500u}, {208, 10u}, {209, 131072u},
                           {211, 32u}, {215, p.stanceBarOrder}, {225, 2u}});
        return c;
    }
    // Paladin family 10, holy school, radius record 23, the global cooldown of
    // category 133 (38 on Devotion Aura rank 9), SpellFamilyFlags[2] 0x20.
    c.insert(c.end(), {{4, 151322624u}, {6, 17u}, {7, 1114112u}, {8, 3145728u}, {11, 4u}, {92, 23u},
                       {205, p.recoveryCategory}, {206, 1500u}, {208, 10u}, {211, 32u}, {225, 2u}});
    if (p.profile == kLocalAreaAuraProfileDevotion) {
        c.insert(c.end(), {{37, p.maxLevel}, {95, kSourceAuraModResistance}, {209, 64u}});
    } else {
        c.insert(c.end(), {{95, kSourceAuraModResistanceExclusive}, {209, 67108864u}, {210, 16u},
                           {215, p.stanceBarOrder}});
    }
    return c;
}

/// Decode the reviewed raid area aura. Returns true when this row is one, in
/// which case the caller skips the ordinary damage/heal/buff effect rules for
/// it; returns false otherwise, having stated a reason for every area producer
/// that is recognisably one of the rejected shapes and staying silent about
/// rows this decoder has no business speaking for.
///
/// `Tables` must supply the spell, duration and radius tables with their id
/// indices; a table view without SpellRadius.dbc rejects rather than guesses.
template <class Tables>
inline bool decodeClientAreaAuraProfile(const Tables& t, uint32_t row, LocalSpellDefinition& d) {
    const auto u = [&](uint32_t c) { return t.spells->getUInt32(row, c); };
    const auto i = [&](uint32_t c) { return t.spells->getInt32(row, c); };
    const auto f = [&](uint32_t c) { return t.spells->getFloat(row, c); };
    const auto reject = [&](const char* reason) {
        if (d.unsupportedReason.empty()) d.unsupportedReason = reason;
        return false;
    };
    // A shapeshift's effects belong to the local form rules, which the ordinary
    // effect loop already hands them; this decoder never speaks for one.
    if (d.formId || u(0) != d.id) return false;

    // Which area producer, if any, this row is. Anything outside the reviewed
    // raid shape gets its own reason, so no area producer is silently dropped.
    bool raid = false, persistent = false, party = false, foreign = false, totem = false;
    for (uint32_t effect = 0; effect < 3; ++effect) {
        switch (u(71 + effect)) {
            case kSourceEffectApplyAreaAuraRaid: raid = true; break;
            case kSourceEffectPersistentAreaAura: persistent = true; break;
            case kSourceEffectApplyAreaAuraParty: party = true; break;
            case kSourceEffectApplyAreaAuraPet:
            case kSourceEffectApplyAreaAuraFriend:
            case kSourceEffectApplyAreaAuraEnemy:
            case kSourceEffectApplyAreaAuraOwner: foreign = true; break;
            // A totem is a creature, and the aura the group receives is a
            // separate effect-65 spell that creature casts (audit 4.3). Whether
            // a summon is a totem lives in SummonProperties.dbc, which this
            // import does not load, so the whole Shaman summon family - the one
            // family every totem row belongs to - is rejected rather than
            // guessed, exactly as local_pet_import.hpp rejects effect 28.
            case kSourceEffectSummon:
                if (u(spell335::SpellFamily) == kSourceSpellFamilyShaman && u(113 + effect)) totem = true;
                // an item's guardian of the Shaman family (the jewelcrafted boar figurines: SummonProperties 61,
                // SUMMON_CATEGORY_ALLY / SUMMON_TYPE_GUARDIAN) is no totem, where the SummonProperties table is at hand.
                if (totem && d.itemSpell && t.summons) {
                    const auto props = Tables::lookup(t.summonIndex, u(113 + effect));
                    if (props >= 0 && t.summons->getUInt32(uint32_t(props), 1) == 1 && t.summons->getUInt32(uint32_t(props), 3) == 2) totem = false;
                    // P13 nor a SUMMON_TYPE_MINIPET (5) of SUMMON_CATEGORY_ALLY (the Figurine - Dark Iron Scorpid's 26614: SummonProperties
                    // 407, Spell::EffectSummonType's MINIPET case - the figurines' timed companion beside their aura).
                    if (props >= 0 && t.summons->getUInt32(uint32_t(props), 1) == 1 && t.summons->getUInt32(uint32_t(props), 3) == 5) totem = false;
                }
                break;
            default: break;
        }
    }
    if (persistent) {
        // the character ground effects the effect loop decodes: PERIODIC_DAMAGE
        // at TARGET_DEST_CASTER (/ DEST_AREA_ENEMY) or TARGET_DEST_DYNOBJ_ENEMY, and
        // Death and Decay's PERIODIC_DUMMY at the destination.
        bool ground = !raid && !party && !foreign && !totem;
        for (uint32_t effect = 0; effect < 3; ++effect) {
            if (u(71 + effect) != kSourceEffectPersistentAreaAura) continue;
            const auto aura = u(95 + effect), a = u(86 + effect), b = u(89 + effect);
            const bool atCaster = a == 18 && (b == 16 || !b), atDest = (a == 28 || a == 16) && !b;
            // P13 an item child's at TARGET_DEST_CASTER_FRONT / UNIT_DEST_AREA_ENEMY (Argent Glory 54492; itemGroundFront).
            const bool atFront = d.itemSpell && d.triggeredOnly && a == 47 && b == 16;
            // and a magic destination channel's DUMMY (decodeClientChannelProfile);
            // Volley's of the RANGED class, its cast time negative (instant).
            const bool channelMarker = aura == 4 && a == 28 && !b && (u(5) & 0x44u) == 0x4u &&
                ((u(213) == 1 && u(28) == 1) || (u(213) == 3 && u(spell335::SpellFamily) == 9 && (u(28) == 1 || u(28) == 18)));
            // Hurricane's MOD_DECREASE_SPEED and MOD_MELEE_HASTE at the
            // destination of a magic destination channel (decodeClientChannelProfile).
            const bool hurricane = (aura == 33 || aura == 138) && a == 28 && !b && (u(5) & 0x44u) == 0x4u && u(213) == 1 && u(28) == 1 &&
                u(spell335::SpellFamily) == 7;
            // an item's inert one (the Smoke Flares: no aura or a DUMMY, nothing in it).
            const bool inertItem = d.itemSpell && (aura == 0 || aura == 4) && !u(98 + effect) && !u(116 + effect) &&
                int32_t(u(80 + effect)) + int32_t(u(74 + effect)) == 0;
            // Flare's DISPEL_IMMUNITY of stealth / invisibility at the destination.
            const bool flare = aura == 41 && atDest && u(spell335::SpellFamily) == 9 && (u(110 + effect) == 5 || u(110 + effect) == 6);
            if (!((aura == 3 && (atCaster || atDest || atFront)) || (aura == 226 && atDest && u(spell335::SpellFamily) == 15) || channelMarker || hurricane || inertItem || flare)) ground = false;
        }
        if (ground) return false;
        return reject("Persistent area auras own a dynamic object and are not implemented");
    }
    if (totem) return reject("Totem summons and the area auras their creature casts are not implemented");
    if (foreign) return reject("Pet, friend, enemy and owner area auras are not implemented");
    // a self channel's party DUMMY (Tranquility): the aura nothing reads; the
    // channel's trigger is decodeClientChannelProfile's.
    if (party && !raid && (u(5) & 0x44u) == 0x40u && [&] {
            for (uint32_t effect = 0; effect < 3; ++effect)
                if (u(71 + effect) == 35 && (u(95 + effect) != 4 || u(86 + effect) != 29 || u(89 + effect) || u(116 + effect)))
                    return false;
            return true;
        }()) return false;
    // Crusader Aura, pinned column by column: two raid effects and one
    // party effect, all three at the caster with radius record 23.
    const bool crusader = d.id == 32223 && matchesClientSourceColumnList(t, row, {
        {4, 151322624u}, {6, 17u}, {7, 1114112u}, {8, 3145728u}, {10, 4096u}, {11, 4u}, {28, 1u}, {35, 101u},
        {38, 62u}, {39, 62u}, {40, 21u}, {46, 1u}, {68, 4294967295u},
        {71, kSourceEffectApplyAreaAuraRaid}, {72, kSourceEffectApplyAreaAuraRaid}, {73, kSourceEffectApplyAreaAuraParty},
        {74, 1u}, {75, 1u}, {76, 1u}, {80, 19u}, {81, 19u}, {82, 19u},
        {86, kSourceTargetUnitCaster}, {87, kSourceTargetUnitCaster}, {88, kSourceTargetUnitCaster},
        {92, 23u}, {93, 23u}, {94, 23u}, {95, kSourceAuraModMountedSpeedNotStack}, {96, 211u}, {97, 210u},
        {205, 133u}, {206, 1500u}, {208, 10u}, {209, 67108864u}, {210, 16u}, {211, 32u},
        {213, 1u}, {214, 1u}, {215, 7u}, {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}, {225, 2u}});
    // Trueshot Aura (19506), pinned column by column: two raid effects at
    // the caster, radius records 12 (100 yd) and 11 (45 yd).
    const bool trueshot = d.id == 19506 && raid && !party && matchesClientSourceColumnList(t, row, {
        {4, 151060480u}, {8, 2097152u}, {10, 67108864u}, {11, 268435456u}, {28, 1u}, {31, 8u}, {35, 101u}, {38, 40u},
        {39, 40u}, {40, 21u}, {46, 1u}, {68, 4294967295u}, {71, kSourceEffectApplyAreaAuraRaid}, {72, kSourceEffectApplyAreaAuraRaid},
        {74, 1u}, {75, 1u}, {80, 9u}, {81, 9u}, {86, kSourceTargetUnitCaster}, {87, kSourceTargetUnitCaster}, {92, 12u}, {93, 11u},
        {95, kSourceAuraModRangedAttackPowerPct}, {96, kSourceAuraModAttackPowerPct}, {205, 133u}, {206, 1500u}, {208, 9u},
        {210, 2097152u}, {214, 1u}, {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}, {225, 64u}, {231, 1065353216u}});
    // Moonkin Aura (24907), cast by Moonkin Form: MOD_SPELL_CRIT_CHANCE +5 at
    // radius record 12 (100 yd) and a zero MOD_RATING (CR_CRIT_SPELL, Improved
    // Moonkin Form's to raise) at record 11 (45 yd); ProcFlags at chance 0.
    const bool moonkinAura = d.id == 24907 && raid && !party && matchesClientSourceColumnList(t, row, {
        {4, 16u}, {5, 1024u}, {8, 2097152u}, {10, 67108864u}, {11, 268435456u}, {12, 1073741824u}, {28, 1u}, {34, 65536u},
        {37, 70u}, {38, 40u}, {39, 40u}, {40, 21u}, {46, 1u}, {68, 4294967295u}, {71, kSourceEffectApplyAreaAuraRaid},
        {72, kSourceEffectApplyAreaAuraRaid}, {74, 1u}, {80, 4u}, {86, kSourceTargetUnitCaster}, {87, kSourceTargetUnitCaster},
        {92, 12u}, {93, 11u}, {95, kSourceAuraModSpellCritChance}, {96, 189u}, {111, 1024u}, {208, 7u}, {210, 8192u},
        {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}, {225, 8u}});
    // Tree of Life's 34123 (HandleShapeshiftBoosts): MOD_HEALING_PCT +6 at
    // radius record 12 (100 yd).
    const bool treeAura = d.id == 34123 && raid && !party && matchesClientSourceColumnList(t, row, {
        {4, 134217728u}, {5, 1024u}, {6, 268435456u}, {8, 1048576u}, {10, 67108864u}, {11, 268435456u}, {12, 2u}, {28, 1u},
        {35, 101u}, {38, 50u}, {39, 50u}, {40, 21u}, {46, 1u}, {68, 4294967295u}, {71, kSourceEffectApplyAreaAuraRaid}, {74, 1u},
        {80, 5u}, {86, kSourceTargetUnitCaster}, {92, 12u}, {95, kSourceAuraModHealingPct}, {110, 127u}, {128, 208u}, {129, 18u},
        {208, 7u}, {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u}, {225, 1u}});
    // Rampage (29801), the warrior talent's owner-bound raid aura: MOD_CRIT_PERCENT +5 at radius record 12
    // (100 yd), DurationIndex 0 - the passive lives while the rank is learned.
    const bool rampage = d.id == 29801 && raid && !party && matchesClientSourceColumnList(t, row, {{4,80u},{10,1073741824u},{11,268435456u},{28,1u},{39,1u},{41,1u},{46,1u},{68,4294967295u},{71,65u},{74,1u},{75,1u},{80,4u},{81,4294967295u},{86,1u},{87,1u},{92,12u},{95,52u},{133,2006u},{208,4u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});
    // the DK talents' owner-bound raid auras with a self effect beside them: Abomination's Might (53137 / 53138:
    // raid MOD_ATTACK_POWER_PCT and MOD_RANGED_ATTACK_POWER_PCT +5/+10, self MOD_TOTAL_STAT_PERCENTAGE strength +1/+2)
    // and Improved Icy Talons (55610: raid MOD_MELEE_HASTE +20, self MOD_MELEE_RANGED_HASTE +5).
    const bool abomination = ((d.id == 53137 && matchesClientSourceColumnList(t, row, {{4,80u},{11,268435456u},{28,1u},{46,1u},{68,4294967295u},{71,65u},{72,6u},{73,65u},{74,1u},{75,1u},{76,1u},{80,4u},{82,4u},{86,1u},{87,1u},{88,1u},{92,12u},{94,12u},{95,166u},{96,137u},{97,167u},{133,2729u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}})) ||
        (d.id == 53138 && matchesClientSourceColumnList(t, row, {{4,80u},{11,268435456u},{28,1u},{46,1u},{68,4294967295u},{71,65u},{72,6u},{73,65u},{74,1u},{75,1u},{76,1u},{80,9u},{81,1u},{82,9u},{86,1u},{87,1u},{88,1u},{92,12u},{94,12u},{95,166u},{96,137u},{97,167u},{133,2729u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{229,1065353216u}}))) && raid && !party;
    const bool icyTalons = d.id == 55610 && raid && !party && matchesClientSourceColumnList(t, row, {{4,80u},{11,268435456u},{28,1u},{38,1u},{39,1u},{41,5u},{46,1u},{68,4294967295u},{71,65u},{72,6u},{74,1u},{75,1u},{76,1u},{80,19u},{81,4u},{82,4294967295u},{86,1u},{87,1u},{92,12u},{95,138u},{96,192u},{122,2u},{125,12589815u},{128,4194437u},{133,3785u},{208,15u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,16u},{226,1205u}});
    // Unleashed Rage (30802 / 30808 / 30809): self MOD_EXPERTISE +3/+6/+9 in effect 0, raid
    // MOD_ATTACK_POWER_PCT and MOD_RANGED_ATTACK_POWER_PCT +4/+7/+10 in effects 1 and 2.
    const bool unleashedRage = raid && !party && ((d.id == 30802 && matchesClientSourceColumnList(t, row, {{4,80u},{10,1073741824u},{11,268435456u},{28,1u},{34,20u},{35,100u},{46,1u},{68,4294967295u},{71,6u},{72,65u},{73,65u},{74,1u},{75,1u},{76,1u},{80,2u},{81,3u},{82,3u},{86,1u},{87,1u},{88,1u},{93,12u},{94,12u},{95,240u},{96,166u},{97,167u},{110,1u},{133,2021u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u}})) ||
        (d.id == 30808 && matchesClientSourceColumnList(t, row, {{4,80u},{10,1073741824u},{11,268435456u},{28,1u},{46,1u},{68,4294967295u},{71,6u},{72,65u},{73,65u},{74,1u},{75,1u},{76,1u},{80,5u},{81,6u},{82,6u},{86,1u},{87,1u},{88,1u},{93,12u},{94,12u},{95,240u},{96,166u},{97,167u},{110,1u},{133,2021u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u}})) ||
        (d.id == 30809 && matchesClientSourceColumnList(t, row, {{4,80u},{10,1073741824u},{11,268435456u},{28,1u},{46,1u},{68,4294967295u},{71,6u},{72,65u},{73,65u},{74,1u},{75,1u},{76,1u},{80,8u},{81,9u},{82,9u},{86,1u},{87,1u},{88,1u},{93,12u},{94,12u},{95,240u},{96,166u},{97,167u},{110,1u},{133,2021u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u},{230,1065353216u}})));
    // Arcane Empowerment (31579 / 31582 / 31583): self ADD_FLAT_MODIFIER SPELL_BONUS_DAMAGE +3/+6/+9 on Arcane
    // Missiles and Arcane Blast in effect 0, raid MOD_DAMAGE_PERCENT_DONE +1/+2/+3 (all schools) in effect 1.
    const bool arcaneEmpowerment = raid && !party && ((d.id == 31579 && matchesClientSourceColumnList(t, row, {{4,80u},{11,268435456u},{28,1u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,65u},{74,1u},{75,1u},{80,2u},{86,1u},{87,1u},{93,12u},{95,107u},{96,79u},{110,24u},{111,127u},{122,538968064u},{125,536870912u},{133,225u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}})) ||
        (d.id == 31582 && matchesClientSourceColumnList(t, row, {{4,80u},{11,268435456u},{28,1u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,65u},{74,1u},{75,1u},{80,5u},{81,1u},{86,1u},{87,1u},{93,12u},{95,107u},{96,79u},{110,24u},{111,127u},{122,538968064u},{125,536870912u},{133,225u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}})) ||
        (d.id == 31583 && matchesClientSourceColumnList(t, row, {{4,80u},{11,268435456u},{28,1u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,6u},{72,65u},{74,1u},{75,1u},{80,8u},{81,2u},{86,1u},{87,1u},{93,12u},{95,107u},{96,79u},{110,24u},{111,127u},{122,538968064u},{125,2048u},{133,225u},{208,3u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}})));
    // Elemental Oath (51466 / 51470): raid MOD_SPELL_CRIT_CHANCE +3/+5 (its misc and leftover masks unread); the
    // EFFECT1 SpellInfoCorrections makes a modifier is read by spell_sha_clearcasting as Clearcasting's damage +5/+10.
    const bool elementalOath = raid && !party && ((d.id == 51466 && matchesClientSourceColumnList(t, row, {{4,80u},{10,1073741824u},{11,268435456u},{28,1u},{39,1u},{46,1u},{68,4294967295u},{71,65u},{74,1u},{75,1u},{80,2u},{81,4u},{86,1u},{92,12u},{95,57u},{110,23u},{125,2099200u},{133,3053u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}})) ||
        (d.id == 51470 && matchesClientSourceColumnList(t, row, {{4,80u},{10,1073741824u},{11,268435456u},{28,1u},{34,87040u},{35,100u},{39,1u},{46,1u},{68,4294967295u},{71,65u},{74,1u},{75,1u},{80,4u},{81,9u},{86,1u},{92,12u},{95,57u},{123,16384u},{125,2099200u},{133,3053u},{208,11u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}})));
    if (elementalOath) d.passiveElementalOathPct = uint8_t(i(81) + int32_t(u(75)));
    const bool ownerBoundTalent = rampage || abomination || icyTalons || unleashedRage || arcaneEmpowerment || elementalOath;
    // Leader of the Pack's 24932 (HandleShapeshiftBoosts in cat and bear forms): MOD_CRIT_PERCENT +5 at radius record
    // 12 (100 yd), a zero DUMMY (Improved Leader of the Pack's heal) and a zero MOD_RATING at record 11.
    const bool leaderOfThePack = d.id == 24932 && raid && !party && matchesClientSourceColumnList(t, row, {{5,1024u},{8,2097152u},{11,268435456u},{12,145u},{28,1u},{34,4436u},{35,100u},{40,21u},{46,1u},{68,4294967295u},{71,65u},{72,65u},{73,65u},{74,1u},{75,1u},{76,1u},{80,4u},{81,4294967295u},{82,4294967295u},{86,1u},{87,1u},{88,1u},{92,12u},{93,11u},{94,11u},{95,52u},{96,4u},{97,189u},{112,768u},{133,312u},{208,7u},{210,2048u},{216,1065353216u},{217,1065353216u},{218,1065353216u},{225,1u}});
    const bool perEffectRadii = trueshot || moonkinAura || leaderOfThePack;
    // a spell_area aura's party effects that are all MOD_INVISIBILITY_DETECT / FORCE_REACTION at the caster (Savage
    // Ledge: See Instructor Hroegar's Invisibility 56057): the effect loop carries them on the holder (areaAuraSelf).
    if (party && !raid && d.areaAuraSpell && [&] {
            for (uint32_t effect = 0; effect < 3; ++effect)
                if (u(71 + effect) == 35 && ((u(95 + effect) != 19 && u(95 + effect) != 139) || u(86 + effect) != 1 || u(89 + effect) || u(116 + effect)))
                    return false;
            return true;
        }()) return false;
    // an item's timed APPLY_AREA_AURA_PARTY effects all at the caster (the pendants, Admiral's Hat): the effect loop
    // decodes them as the holder's aura and the runtime keeps the party members in range under it (itemPartyAuraRadius).
    if (party && !raid && !foreign && !persistent && d.itemSpell && [&] {
            for (uint32_t effect = 0; effect < 3; ++effect)
                if (u(71 + effect) && (u(71 + effect) != kSourceEffectApplyAreaAuraParty || u(86 + effect) != 1 || u(89 + effect) || u(116 + effect)))
                    return false;
            return true;
        }()) return false;
    if (party && !crusader) return reject("Party area auras are not implemented");
    if (!raid) return false;
    // an item spell's one APPLY_AREA_AURA_RAID of PERIODIC_HEAL at TARGET_UNIT_TARGET_ALLY (Fountain of Light 71864 /
    // 71866): the aura stands on the explicit ally, not on the caster - the effect loop carries it (areaHealAuraRadius).
    if (d.itemSpell && u(71) == kSourceEffectApplyAreaAuraRaid && u(86) == kSourceTargetUnitTargetAlly && !u(89) && u(95) == 8 &&
        !u(72) && !u(73) && !u(116)) return false;

    // Every carried effect is the reviewed raid effect, anchored on the caster,
    // with no secondary target and one shared radius record.
    uint32_t radiusIndex = 0;
    uint8_t mask = 0;
    for (uint32_t effect = 0; effect < 3; ++effect) {
        const auto type = u(71 + effect);
        if (!type || (crusader && effect)) continue; // 4.99 the flight-speed effects
        // the owner-bound talent's own effect on its holder: the rank's passive field, not the emitter.
        if (((abomination || icyTalons) && effect == 1 || (unleashedRage || arcaneEmpowerment) && effect == 0) && type == 6 && u(86 + effect) == kSourceTargetUnitCaster && !u(89 + effect) && i(74 + effect) == 1) {
            const int32_t self = i(80 + effect) + 1;
            if (unleashedRage && u(95 + effect) == 240 && u(110 + effect) == 1 && self > 0 && self <= 100) { d.passiveExpertise = uint8_t(self); continue; }
            if (arcaneEmpowerment && u(95 + effect) == 107 && u(110 + effect) == 24 && self > 0 && self <= 100) {
                auto& mod = d.passiveCastModifiers[0]; mod.operation = 24; mod.percentage = false; mod.active = true; mod.amount = self;
                for (unsigned k = 0; k < 3; ++k) mod.mask[k] = u(spell335::EffectClassMask + k);
                continue;
            }
            if (abomination && u(95 + effect) == 137 && !u(110 + effect) && self > 0 && self <= 10) { d.passiveTotalStatPct[0] = uint8_t(self); continue; }
            if (icyTalons && u(95 + effect) == 192 && self > 0 && self <= 100) { d.passiveMeleeHastePct = uint8_t(self); d.passiveRangedHastePct = uint8_t(self); continue; }
            return reject("Area aura mixed with an unreviewed effect is not implemented");
        }
        if (type != kSourceEffectApplyAreaAuraRaid)
            return reject("Area aura mixed with an unreviewed effect is not implemented");
        const auto target = u(86 + effect);
        if (target == kSourceTargetDestCaster || target == kSourceTargetUnitTargetAlly ||
            target == kSourceTargetSrcCaster)
            return reject("Source- and destination-anchored area auras are not implemented");
        if (target != kSourceTargetUnitCaster)
            return reject("Unreviewed area aura implicit target is not implemented");
        if (u(89 + effect)) return reject("Secondary area aura targeting is not implemented");
        if (radiusIndex && u(92 + effect) != radiusIndex && !perEffectRadii)
            return reject("Per-effect area aura radii are not implemented");
        if (!radiusIndex) radiusIndex = u(92 + effect);
        mask = uint8_t(mask | (1u << effect));
    }
    if (!mask || (mask & ~kLocalAreaAuraEffectMaskAll)) return reject("Unreviewed area aura effect mask");
    // No effect of an admitted spell carries a per-effect class mask; one would
    // select which other spells the aura modifies, which this ruleset cannot do.
    // an empty effect's leftover mask carries nothing (Tree of Life's 34123 slot 2).
    for (uint32_t column = spell335::EffectClassMask; column < spell335::EffectClassMask + 9; ++column)
        if (u(column) && (mask & (1u << ((column - spell335::EffectClassMask) / 3))) && !icyTalons/* 4.752 MOD_MELEE_HASTE reads no class mask */ && !arcaneEmpowerment/* 4.754 nor MOD_DAMAGE_PERCENT_DONE */ && !elementalOath/* 4.755 nor MOD_SPELL_CRIT_CHANCE */)
            return reject("Per-effect area aura class masks are not implemented");

    // Fixed radius only, the same rule the importer already applies to the
    // arcane area profile: no per-level growth and no minimum/maximum spread.
    const auto radiusRow = radiusIndex ? Tables::lookup(t.radiusIndex, radiusIndex) : -1;
    if (!t.radii || radiusRow < 0) return reject("Area aura radius record missing");
    const auto radius = t.radii->getFloat(uint32_t(radiusRow), 1);
    const auto radiusPerLevel = t.radii->getFloat(uint32_t(radiusRow), 2);
    const auto radiusMax = t.radii->getFloat(uint32_t(radiusRow), 3);
    if (!std::isfinite(radius) || radius <= 0 || radius > kLocalAreaAuraMaxRadius ||
        radiusPerLevel != 0 || radiusMax != radius)
        return reject("Variable or unsupported area aura radius");
    // every carried effect's own fixed radius; the emitter's reach is the widest.
    std::array<float, 3> radii{};
    float widest = radius;
    for (uint32_t effect = 0; effect < 3; ++effect) {
        if (!(mask & (1u << effect))) continue;
        const auto r = Tables::lookup(t.radiusIndex, u(92 + effect));
        if (r < 0) return reject("Area aura radius record missing");
        const auto value = t.radii->getFloat(uint32_t(r), 1);
        if (!std::isfinite(value) || value <= 0 || value > kLocalAreaAuraMaxRadius ||
            t.radii->getFloat(uint32_t(r), 2) != 0 || t.radii->getFloat(uint32_t(r), 3) != value)
            return reject("Variable or unsupported area aura radius");
        radii[effect] = value;
        widest = std::max(widest, value);
    }

    // SpellDuration.dbc -1: the emitter lives until it is replaced or cancelled.
    // A DurationIndex of 0 is the owner-bound passive lifetime of the totem
    // effect-spells and of the passive auras, which is a different lifecycle.
    if (!u(40) && !ownerBoundTalent) return reject("Area auras without a duration record are owner-bound and not implemented");
    if (u(40)) {
        const auto durationRow = Tables::lookup(t.durationIndex, u(40));
        if (durationRow < 0) return reject("Area aura duration record missing");
        if (t.durations->getInt32(uint32_t(durationRow), 1) != -1 ||
            t.durations->getInt32(uint32_t(durationRow), 2) != 0 ||
            t.durations->getInt32(uint32_t(durationRow), 3) != -1)
            return reject("Only the indefinite area aura duration is implemented");
    } else if (u(40)) return reject("Owner-bound area aura with a duration");

    // The emitter is a player. A creature-cast area aura needs the NPC aura
    // storage and lifecycle this package does not own.
    if (!d.allowableClasses || (d.allowableClasses & ~kSourcePlayerClassMask))
        return reject("Area aura caster is not a player class");

    std::array<uint8_t, 3> types{};
    std::array<int32_t, 3> amounts{};
    std::array<uint32_t, 3> miscValues{};
    for (uint32_t effect = 0; effect < 3; ++effect) {
        if (!(mask & (1u << effect))) continue;
        const auto aura = u(95 + effect);
        if (aura > 255) return reject("Unreviewed area aura type");
        // SpellEffectInfo::CalcValue (SpellInfo.cpp:409-448): with DieSides == 1
        // the amount is exactly BasePoints + 1 and nothing scales it, so a
        // per-level term, a die range, a periodic tick, a chain, an item, a
        // trigger or a combo term would all be amounts this cannot reproduce.
        // Aspect of the Pack's PROC_TRIGGER_SPELL marker names Dazed (its
        // child is admitted with the weapon children, as Aspect of the Cheetah's).
        const bool packDaze = d.id == 13159 && effect == 1 && aura == 42 && u(116 + effect) == 15571 && i(80 + effect) == -1;
        if (packDaze) d.takenDazeSpell = 15571;
        // Moonkin Aura's MOD_RATING: DieSides 0 and base 0, CalcValue 0.
        const bool zeroMarker = moonkinAura && effect == 1 && aura == 189 && !i(74 + effect) && !i(80 + effect);
        if ((i(74 + effect) != 1 && !zeroMarker) || f(77 + effect) != 0 || u(83 + effect) ||
            u(98 + effect) || f(spell335::EffectValueMultiplier + effect) != 0 ||
            u(104 + effect) || u(107 + effect) || u(113 + effect) || (u(116 + effect) && !packDaze) ||
            f(119 + effect) != 0)
            return reject("Scaling, periodic or triggered area aura effects are not implemented");
        const auto base = i(80 + effect);
        if (base < -1 || base > 100000) return reject("Invalid area aura effect amount");
        const int32_t amount = zeroMarker ? 0 : base + 1;
        // aura 22 on armor (EffectMiscValue 1) and aura 143 on magic
        // schools (a mask inside 2..64) join the damage shield.
        const auto misc = u(110 + effect);
        const bool behaviour = aura == kSourceAuraDamageShield ||
            (aura == kSourceAuraModResistance && misc == 1) ||
            (aura == kSourceAuraModResistanceExclusive && misc && !(misc & ~126u)) ||
            (aura == kSourceAuraReducePushback && misc == 127 && base + 1 <= 100) || // 4.72 Concentration Aura
            (aura == kSourceAuraModIncreaseSpeed && !misc && base + 1 <= 200) || // 4.79 Aspect of the Pack
            (crusader && aura == kSourceAuraModMountedSpeedNotStack && !misc && base + 1 <= 100) || // 4.99
            (trueshot && (aura == kSourceAuraModAttackPowerPct || aura == kSourceAuraModRangedAttackPowerPct) && !misc && base + 1 <= 100) || // 4.332
            (moonkinAura && aura == kSourceAuraModSpellCritChance && !effect && !misc && base + 1 <= 100) || // 4.333
            (treeAura && aura == kSourceAuraModHealingPct && !effect && misc == 127 && base + 1 <= 100) || // 4.334
            (rampage && aura == 52 && !effect && !misc && base + 1 <= 100) || // 4.751
            ((abomination || unleashedRage) && (aura == kSourceAuraModAttackPowerPct || aura == kSourceAuraModRangedAttackPowerPct) && !misc && base + 1 <= 100) || // 4.752, 4.753
            (icyTalons && aura == 138 && !effect && !misc && base + 1 <= 100) || // 4.752
            (arcaneEmpowerment && aura == 79 && effect == 1 && misc == 127 && base + 1 <= 100) || // 4.754
            (elementalOath && aura == kSourceAuraModSpellCritChance && !effect && base + 1 <= 100) || // 4.755
            (leaderOfThePack && aura == 52 && !effect && !misc && base + 1 <= 100); // 4.756
        // Only these types have local behaviour.
        // Every other type is admitted only as the reference's zero-amount
        // marker, whose base points are -1 (audit 1.6 correction 1).
        if (!behaviour && base != -1 && !zeroMarker) return reject("Area aura type has no local behaviour");
        if (behaviour && amount <= 0) return reject("Reviewed area aura effect carries no amount");
        // One emitter record holds one amount and it is effect zero's, so a
        // later slot with an amount is data this ruleset would have to drop.
        const uint32_t first = mask ? uint32_t(__builtin_ctz(mask)) : 0u; // 4.753 an owner-bound talent's first carried effect
        if (effect != first && amount && !((trueshot || abomination || unleashedRage) && amount == amounts[first])) return reject("Only the first area aura effect may carry an amount"); // 4.332 or effect zero's own amount again
        types[effect] = uint8_t(aura);
        amounts[effect] = amount;
        miscValues[effect] = u(110 + effect);
    }
    // A spell of markers alone has no observable behaviour at all; admitting it
    // would put an emitter on the paladin that does nothing.
    // Unleashed Rage carries its raid effects in slots 1 and 2; the emitter amount is its first carried one.
    if ((!(mask & 1) && !unleashedRage && !arcaneEmpowerment) || !amounts[mask ? __builtin_ctz(mask) : 0]) return reject("Area aura carries no implemented effect");

    // Column pin. The shape gate above says what the ruleset can run; this says
    // what has actually been read, column by column, out of the player's own
    // Spell.dbc. Columns 131-203 are presentation. EffectBasePoints[1..2] are
    // pinned as -1 rather than 0 and EffectMiscValue[2] as 127 only on rank one:
    // the record is validated as written, never as tidied.
    uint8_t kind = kLocalAreaAuraProfileRetribution;
    if (trueshot || moonkinAura || treeAura || ownerBoundTalent || leaderOfThePack) {
        kind = kLocalAreaAuraProfileTrueshot;
    } else if (crusader) {
        kind = kLocalAreaAuraProfileCrusader;
    } else if (const auto* single = clientSingleAreaAuraProfile(d.id)) {
        if (!matchesClientSourceColumnList(t, row, clientSingleAreaAuraColumns(*single)))
            return reject("Unreviewed area aura source columns");
        kind = single->profile;
    } else if (const auto* profile = clientRetributionAuraProfile(d.id); !profile) {
        return reject("Unreviewed area aura source profile");
    } else if (!matchesClientSourceColumns(t, row,
        {{4, 151322624u}, {6, 17u}, {7, 1114112u}, {8, 3145728u}, {10, 1073741824u}, {11, 4u},
         {28, 1u}, {35, 101u}, {38, profile->level}, {39, profile->level}, {40, 21u}, {46, 1u},
         {68, 4294967295u},
         {71, kSourceEffectApplyAreaAuraRaid}, {72, kSourceEffectApplyAreaAuraRaid},
         {73, kSourceEffectApplyAreaAuraRaid}, {74, 1u}, {75, 1u}, {76, 1u},
         {80, profile->basePoints}, {81, 4294967295u}, {82, 4294967295u},
         {86, kSourceTargetUnitCaster}, {87, kSourceTargetUnitCaster}, {88, kSourceTargetUnitCaster},
         {92, 23u}, {93, 23u}, {94, 23u},
         {95, kSourceAuraDamageShield}, {96, 79u}, {97, 193u},
         {111, 127u}, {112, profile->meleeSlowMisc},
         {205, 133u}, {206, 1500u}, {208, 10u}, {209, 8u}, {211, 32u},
         {213, 1u}, {214, 1u}, {215, 1u},
         {216, 1065353216u}, {217, 1065353216u}, {218, 1065353216u},
         {225, 2u}, {229, 1023879938u}}))
        return reject("Unreviewed Retribution Aura source columns");

    d.areaAuraProfile = kind;
    d.areaAuraTalentPassive = ownerBoundTalent;
    d.areaAuraEffectMask = mask;
    d.areaAuraTypes = types;
    d.areaAuraAmounts = amounts;
    d.areaAuraMiscValues = miscValues;
    d.areaAuraRadius = perEffectRadii ? widest : radius;
    if (perEffectRadii) d.areaAuraRadii = radii;
    // The emitter is not a lease: SpellDuration.dbc row 21 is -1, so the local
    // duration stays zero and the indefinite flag carries the source fact.
    d.indefiniteDuration = true;
    d.durationMs = 0;
    return true;
}
}
