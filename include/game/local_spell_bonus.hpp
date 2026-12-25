#pragma once
// Unit::SpellDamageBonusDone / SpellHealingBonusDone of AzerothCore
// 4e80596 for a character's spell: the DoneTotal the caster adds to an
// effect's amount before the percentage modifiers and SPELLMOD_DAMAGE / DOT -
//   spell power x coefficient x CalculateLevelPenalty, the coefficient being
//   the spell_bonus_data row's direct / dot bonus (the spell's own row, else
//   its first rank's: SpellMgr::GetSpellBonusData) or, without a row, the
//   effect's EffectBonusMultiplier (none for a DmgClass NONE spell) - the
//   talent decoder admits no SPELLMOD_BONUS_MULTIPLIER (24) modifier, so the
//   coefficient is the table's;
//   plus the row's ap / ap_dot bonus x the caster's attack power.
// Spell power is the equipment's (Player::_ApplyItemBonuses:
// ITEM_MOD_SPELL_POWER for both, ITEM_MOD_SPELL_DAMAGE_DONE for damage,
// ITEM_MOD_SPELL_HEALING_DONE for healing); the auras that add to it
// (SPELL_AURA_MOD_DAMAGE_DONE / MOD_HEALING_DONE and the stat / attack power
// percentages) have no producer in this realm - 3.84 but a totem's raid aura
// (Flametongue Totem). Tables from
// tools/local_realm/generate_spell_bonus_tables.py.

#include "game/local_heirloom.hpp" // 4.985
#include "game/local_area_aura.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_melee.hpp"
#include "game/local_spell_ranks.hpp"
#include "game/local_ranged.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalSpellBonusRow { uint32_t spell = 0; float direct = 0, dot = 0, ap = 0, apDot = 0; };
struct LocalItemSpellPowerRow { uint32_t item = 0; int32_t power = 0, damage = 0, healing = 0; };

inline constexpr LocalSpellBonusRow kLocalSpellBonus[] = {
#include "game/local_spell_bonus_generated.inc"
};
inline constexpr LocalItemSpellPowerRow kLocalItemSpellPower[] = {
#include "game/local_item_spell_power_generated.inc"
};

/// SpellMgr::GetSpellBonusData: the spell's own row, else its first rank's.
inline const LocalSpellBonusRow* localSpellBonusRow(uint32_t spell) {
    const auto find = [](uint32_t id) -> const LocalSpellBonusRow* {
        const auto it = std::lower_bound(std::begin(kLocalSpellBonus), std::end(kLocalSpellBonus), id,
            [](const LocalSpellBonusRow& row, uint32_t key) { return row.spell < key; });
        return it != std::end(kLocalSpellBonus) && it->spell == id ? &*it : nullptr;
    };
    if (const auto* row = find(spell)) return row;
    const auto first = localSpellRankFirst(spell);
    return first && first != spell ? find(first) : nullptr;
}
inline const LocalItemSpellPowerRow* localItemSpellPower(uint32_t item) {
    const auto it = std::lower_bound(std::begin(kLocalItemSpellPower), std::end(kLocalItemSpellPower), item,
        [](const LocalItemSpellPowerRow& row, uint32_t key) { return row.item < key; });
    return it != std::end(kLocalItemSpellPower) && it->item == item ? &*it : nullptr;
}
/// SpellBaseDamageBonusDone / SpellBaseHealingBonusDone of the equipment:
/// m_baseSpellPower plus m_baseSpellDamage (damage) or m_baseSpellHealing.
inline int32_t localPlayerSpellPower(const LocalRealmPlayer& p, bool healing) {
    int64_t total = 0;
    for (size_t slot = 0; slot < 19 && slot < p.equipment.size(); ++slot)
        if (const auto* row = p.equipment[slot] ? localItemSpellPower(p.equipment[slot]) : nullptr)
            total += int64_t(row->power) + (healing ? row->healing : row->damage);
        else if (p.equipment[slot]) if (const auto h = localHeirloomBonus(p.equipment[slot], p.level); h.active)
            total += int64_t(h.spellPower) + localHeirloomStat(h, 45); // 4.985 getSpellBonus and ITEM_MOD_SPELL_POWER
    total += localItemEnchantTotals(p).spellPower; // 4.136 an enchantment's ITEM_MOD_SPELL_POWER
    return int32_t(std::clamp<int64_t>(total, -1000000, 1000000));
}
/// 3.84 Unit::SpellBaseDamageBonusDone(schoolMask) / SpellBaseHealingBonusDone
/// (Unit.cpp:9078-9110, :9835-9864) of a character: the equipment's spell
/// power (above) plus GetTotalAuraModifier of SPELL_AURA_MOD_DAMAGE_DONE (13)
/// whose MiscValue meets the school mask, or of SPELL_AURA_MOD_HEALING_DONE
/// (135) whose MiscValue is 0 or meets it - here a totem's raid aura
/// (Flametongue Totem: 13 on the magic schools, 135), whose spell the decoder
/// admits only without an equipped item requirement.
inline int32_t localPlayerSpellPower(const LocalRealmPlayer& p, const LocalWorldContent& c, bool healing, uint32_t schoolMask) {
    int64_t total = localPlayerSpellPower(p, healing);
    if (!healing) total += localItemEnchantSchoolDamage(p, schoolMask); // 4.137 an enchantment equip spell's MOD_DAMAGE_DONE
    else total += localItemEquipHealingDone(p, schoolMask); // 4.881 an equip spell's MOD_HEALING_DONE
    for (const auto& a : p.areaAuras) if (localAreaAuraApplies(p, a))
        if (const auto* d = c.spell(a.spellId); d && d->areaAuraProfile)
            for (unsigned k = 0; k < 3; ++k) {
                if (!((a.effectMask >> k) & 1u)) continue;
                const auto misc = d->areaAuraMiscValues[k];
                if (healing ? d->areaAuraTypes[k] == 135 && (!misc || (misc & schoolMask)) : d->areaAuraTypes[k] == 13 && (misc & schoolMask))
                    total += a.amount;
            }
    // a self buff's MOD_DAMAGE_DONE / MOD_HEALING_DONE (Inner Fire).
    if (!p.dead) for (const auto& a : p.statAuras) if (a.remainingMs && a.mapId == p.mapId && a.instanceId == p.instanceId)
        if (const auto* d = c.spell(a.spellId); d && d->unsupportedReason.empty() && !d->passive)
            if (const int32_t base = healing ? d->buffSpellHealing : (d->buffSpellDamageMask & schoolMask) ? d->buffSpellDamage : 0; base) {
                // a Well Fed's RealPointsPerLevel term at the caster level it holds.
                int64_t points = base;
                // a cast's custom BASE_POINT for both effects (Demonic Pact's 48090: MOD_DAMAGE_DONE and MOD_HEALING_DONE).
                if (d->customSpellDamageAmount) points = a.hasProcAmountSnapshot ? int64_t(a.procAmountSnapshot) : 0; // 4.733
                if (d->buffSpellPerLevel != 0.f && a.casterLevel) {
                    int32_t level = a.casterLevel;
                    if (level > int32_t(d->maxLevel) && d->maxLevel > 0) level = int32_t(d->maxLevel);
                    else if (level < int32_t(d->baseLevel)) level = int32_t(d->baseLevel);
                    level -= int32_t(std::max<uint32_t>(d->baseLevel, d->spellLevel));
                    points += int32_t(float(level) * d->buffSpellPerLevel);
                }
                total += points * std::max<int64_t>(1, std::min(a.stacks, d->maxAuraStacks)); // P13 times the stacks (Unstable Power 24659)
            }
    // SPELL_AURA_MOD_SPELL_DAMAGE_OF_STAT_PERCENT (Unit::SpellBaseDamageBonusDone):
    // CalculatePct(GetStat(MiscValueB), amount) on the schools it names (Fel Armor).
    if (!healing && !p.dead) {
        int64_t statPct = 0; uint8_t stat = 0;
        for (const auto& a : p.statAuras) if (a.remainingMs && a.mapId == p.mapId && a.instanceId == p.instanceId)
            if (const auto* d = c.spell(a.spellId); d && d->unsupportedReason.empty() && d->buffSpellPowerStatPct && (d->buffSpellPowerStatMask & schoolMask))
                {statPct += d->buffSpellPowerStatPct; stat = d->buffSpellPowerStat;}
        if (statPct) total += int64_t(std::max(0, localMeleeStats(p, c).attributes[std::min<uint8_t>(stat, 4)])) * statPct / 100;
    }
    // SPELL_AURA_MOD_SPELL_HEALING_OF_STAT_PERCENT (SpellBaseHealingBonusDone).
    if (healing && !p.dead) {
        int64_t statPct = 0; uint8_t stat = 0;
        for (const auto& a : p.statAuras) if (a.remainingMs && a.mapId == p.mapId && a.instanceId == p.instanceId)
            if (const auto* d = c.spell(a.spellId); d && d->unsupportedReason.empty() && d->buffHealingStatPct)
                {statPct += d->buffHealingStatPct; stat = d->buffSpellPowerStat;}
        if (statPct) total += int64_t(std::max(0, localMeleeStats(p, c).attributes[std::min<uint8_t>(stat, 4)])) * statPct / 100;
    }
    // a talent's MOD_SPELL_DAMAGE_OF_ATTACK_POWER (its schools) / MOD_SPELL_HEALING_OF_ATTACK_POWER (Mental Quickness;
    // Sheath of Light).
    if (!p.dead && (p.classId == 7 || p.classId == 2) && validLocalTalents(p))
        for (auto [id, rank] : p.talents)
            if (const auto* s = localTalentSpell(c, id, rank); s && s->passive && s->unsupportedReason.empty() &&
                (healing ? s->passiveApHealingPct != 0 : (s->passiveApSpellDamagePct && (s->passiveApSpellDamageMask & schoolMask))) &&
                localTalentPrerequisitesReady(p, c, *s))
                total += int64_t(std::max(0.f, localMeleeStats(p, c).attackPower)) * (healing ? s->passiveApHealingPct : s->passiveApSpellDamagePct) / 100;
    // a talent's MOD_SPELL_DAMAGE_OF_STAT_PERCENT / MOD_SPELL_HEALING_OF_STAT_PERCENT, each with its own stat.
    if (!p.dead && p.classId >= 1 && p.classId <= 11 && validLocalTalents(p))
        for (auto [id, rank] : p.talents)
            if (const auto* s = localTalentSpell(c, id, rank); s && s->passive && s->unsupportedReason.empty() &&
                (healing ? s->passiveHealingStatPct != 0 : (s->passiveSpellPowerStatPct && (s->passiveSpellPowerStatMask & schoolMask))) &&
                (s->allowableClasses & (1u << (p.classId - 1))) && localTalentPrerequisitesReady(p, c, *s)) {
                // a Stances-bound rank only in its form (Improved Tree of Life).
                if(s->passiveRequiredForms){const auto* f=localActiveForm(p);if(!f||f->form<1||f->form>32||!(s->passiveRequiredForms&(1u<<(f->form-1))))continue;}
                const uint8_t stat = std::min<uint8_t>(healing ? s->passiveHealingStat : s->passiveSpellPowerStat, 4);
                total += int64_t(std::max(0, localMeleeStats(p, c).attributes[stat])) * (healing ? s->passiveHealingStatPct : s->passiveSpellPowerStatPct) / 100;
            }
    return int32_t(std::clamp<int64_t>(total, -1000000, 1000000));
}
/// Unit::CalculateLevelPenalty for a character.
inline float localSpellLevelPenalty(const LocalRealmPlayer& p, const LocalSpellDefinition& d) {
    if (!d.spellLevel || d.spellLevel >= d.maxLevel || !p.level) return 1.f;
    const float penalty = d.spellLevel < 20 ? (20.f - float(d.spellLevel)) * 3.75f : 0.f;
    const float factor = std::min(1.f, (float(d.spellLevel) + 6.f) / float(p.level));
    return factor + factor * -penalty / 100.f; // AddPct(LvlFactor, -LvlPenalty)
}
/// The caster's attack power the bonus reads: the main hand's, or the ranged
/// slot's for a ranged weapon spell that is not MELEE class. 3.44: the
/// reference's own SpellInfo::IsRangedWeaponSpell (a hunter family spell, a
/// ranged or thrown weapon mask, or USES_RANGED_SLOT) instead of a bow, gun
/// or crossbow requirement.
inline float localSpellBonusAttackPower(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d) {
    const bool ranged = localRangedWeaponSpell(d) && d.sourceDamageClass != 2;
    return ranged ? localRangedAttackPower(p, c) : localMeleeStats(p, c).attackPower;
}
/// DoneTotal of Unit::SpellDamageBonusDone (healing false) or
/// SpellHealingBonusDone (healing true) for one effect of a character's spell.
/// 3.59 victimAttackerAp: the target's RANGED_ATTACK_POWER_ATTACKER_BONUS
/// (Hunter's Mark) for a ranged weapon spell, which the reference adds to the
/// caster's attack power the ap / ap_dot rows read.
/// 3.67 doneFlat and apCoeffMod: a family arm's DoneTotal and ApCoeffMod for
/// this victim (Blood Boil at a target with its caster's disease: +95, 1.5835).
inline int32_t localSpellBonusDone(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d,
                                   bool periodic, bool healing, int32_t victimAttackerAp = 0, int32_t doneFlat = 0, float apCoeffMod = 1.f) {
    if (!d.clientSpell || d.npcOnly || p.dead) return 0;
    if (!healing && d.sourceIgnoreCasterModifiers) return 0;
    const auto slot = periodic ? d.periodicEffectSlot : d.directEffectSlot;
    int64_t total = doneFlat;
    float coeff = slot < 3 ? d.bonusMultiplier[slot] : 0.f;
    if (const auto* row = localSpellBonusRow(d.id)) {
        coeff = periodic ? row->dot : row->direct;
        const float ap = periodic ? row->apDot : row->ap;
        // Impurity: AddPct(ApCoeffMod) on a knight spell, before Blood Boil's 1.5835 replaces it.
        if (ap > 0 && d.spellFamily == 15 && apCoeffMod == 1.f && p.classId == 6 && validLocalTalents(p))
            for (auto [id, rank] : p.talents)
                if (const auto* s = localTalentSpell(c, id, rank); s && s->passiveImpurityPct && s->unsupportedReason.empty() && localTalentPrerequisitesReady(p, c, *s))
                    {apCoeffMod *= 1.f + float(s->passiveImpurityPct) / 100.f; break;}
        if (ap > 0) total += int32_t(ap * apCoeffMod * (localSpellBonusAttackPower(p, c, d) + float(victimAttackerAp)));
    } else if (!d.sourceDamageClass) return int32_t(std::clamp<int64_t>(total, -1000000, 1000000));
    const auto power = localPlayerSpellPower(p, c, healing, d.schoolMask); // 3.84 with the totems' auras
    // SpellDamageBonusDone: coeff x 100 through SPELLMOD_BONUS_MULTIPLIER (Glyph of Lava).
    // Player::ApplySpellMod: (coeff x 100) x (1 + percentage) + flat (Shadow and Flame +4..+20 %).
    if (coeff && power) {
        const int32_t flat = localTalentCastModifier(p, c, d, 24, false), pct = localTalentCastModifier(p, c, d, 24, true);
        if (flat || pct) coeff = std::max(0.f, (coeff * 100.f * (1.f + float(pct) / 100.f) + float(flat)) / 100.f);
    }
    if ((healing || coeff) && power) {
        const float factor = localSpellLevelPenalty(p, d);
        total += int32_t(float(power) * coeff * factor);
    }
    return int32_t(std::clamp<int64_t>(total, -1000000, 1000000));
}
/// 4.24 Unit::SpellHealingBonusTaken (Unit.cpp:9705-9832) of a heal on a
/// character with its spell: TakenTotal - SPELL_AURA_MOD_HEALING on the
/// spell's school (Amplify / Dampen Magic) x the coefficient x the target's
/// CalculateLevelPenalty x stack, the coefficient being the spell_bonus_data
/// row's direct / dot one, else none for a DmgClass NONE spell, and for 0 or
/// less the target's CalculateDefaultCoefficient x stack x 1.88; none for a
/// health leech or funnel - then (heal + TakenTotal) x the percentages above.
/// The talent decoder admits no SPELLMOD_BONUS_MULTIPLIER (24) the target
/// would apply, and no admitted heal carries SPELL_ATTR6_IGNORE_HEALTH_MODIFIERS.
inline uint32_t localPlayerHealingTaken(const LocalRealmPlayer& p, const LocalWorldContent& c, uint32_t amount,
                                        const LocalSpellDefinition& spell, bool periodic, uint8_t stacks = 1) {
    const auto flat = localPlayerTakenFlat(p, c, spell.schoolMask, true);
    if (!flat) return localPlayerHealingTaken(p, c, amount);
    const float mod = localPlayerHealingTakenMod(p, c);
    const auto* row = localSpellBonusRow(spell.id);
    int64_t total = 0;
    if ((row || spell.sourceDamageClass) && !spell.takenHealingNoFlat) {
        float coeff = row ? (periodic ? row->dot : row->direct) : 0.f;
        const float stack = float(std::max<uint8_t>(stacks, 1));
        if (coeff <= 0.f) coeff = spell.takenCoefficient[periodic ? 1 : 0] * stack * 1.88f;
        if (coeff > 0.f) total = int32_t(float(flat) * coeff * localSpellLevelPenalty(p, spell) * stack);
    }
    const float heal = float(int64_t(std::min<uint32_t>(amount, 0x7fffffffu)) + total) * mod;
    return uint32_t(std::clamp(heal, 0.0f, 4.0e9f));
}
/// The effect amount with DoneTotal added (before SPELLMOD_DAMAGE / DOT).
/// 4.46 the DoneTotalMod a timed buff gives: SpellDamageBonusDone's
/// MOD_DAMAGE_PERCENT_DONE on the spell's school (none for a spell with the
/// physical school - its weapon modifiers carry it) and SpellPctHealingModsDone's
/// MOD_HEALING_DONE_PERCENT (Divine Shield, Avenging Wrath).
inline float localTimedBuffDoneMultiplier(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d, bool healing) {
    if (p.dead || (!healing && (d.schoolMask & 1u))) return 1.f;
    float multiplier = 1.f;
    for (const auto& a : p.statAuras) {
        if (!a.remainingMs || a.mapId != p.mapId || a.instanceId != p.instanceId) continue;
        const auto* s = c.spell(a.spellId);
        if (!s || !s->unsupportedReason.empty()) continue;
        const int32_t pct = healing ? s->buffHealingDonePct : ((s->buffDamageDoneMask & d.schoolMask) && s->buffDamageDonePct ? int32_t(localStatAuraEffectAmount(a, *s, s->buffDamageDonePct, false)) * std::max<int32_t>(1, std::min(a.stacks, s->maxAuraStacks)) : 0); // 4.390; 4.538 times the stacks
        // Aspect Mastery: the hunter's SPELLMOD_EFFECT2 on her own Aspect of the Viper's MOD_DAMAGE_PERCENT_DONE (+10).
        const int32_t mastery = !healing && s->viperManaProc && (s->buffDamageDoneMask & d.schoolMask) && (!a.casterGuid || a.casterGuid == p.guid) ? localTalentCastModifier(p, c, *s, 12, false) : 0;
        if (pct + mastery) multiplier *= std::max(0.f, 1.f + float(pct + mastery) / 100.f);
        // Sanctified Retribution's 63531: MOD_DAMAGE_PERCENT_DONE of every school, the snapshot's low byte.
        if (!healing && a.spellId == 63531 && a.hasProcAmountSnapshot) multiplier *= 1.f + float(a.procAmountSnapshot & 0xffu) / 100.f;
    }
    // a creature view's MOD_HEALING_DONE_PERCENT on the healer (Stolen Soul): the views' multipliers multiply.
    if (healing) for (const auto& a : p.harmfulAuras)
        if (const auto* s = c.spell(a.spellId); s && s->npcPlayerHealingDonePct)
            multiplier *= std::max(0.f, (100.f + float(int32_t(s->npcPlayerHealingDonePct) * std::max<int32_t>(1, a.stacks))) / 100.f);
    // spell_sha_clearcasting: Clearcasting's (16246) zero MOD_DAMAGE_PERCENT_DONE (fire, nature, frost) takes the
    // holder's Elemental Oath EFFECT1 CalcValue while it lasts.
    if (!healing && (d.schoolMask & 28u) && p.classId == 7 && validLocalTalents(p) &&
        std::any_of(p.statAuras.begin(), p.statAuras.end(), [&](const auto& a){ return a.spellId == 16246 && a.remainingMs && a.mapId == p.mapId && a.instanceId == p.instanceId; }))
        for (auto [id, rank] : p.talents)
            if (const auto* s = localTalentSpell(c, id, rank); s && s->passiveElementalOathPct && s->unsupportedReason.empty() && localTalentPrerequisitesReady(p, c, *s)) {
                multiplier *= 1.f + float(s->passiveElementalOathPct) / 100.f; break; }
    // a raid aura's MOD_DAMAGE_PERCENT_DONE on the spell's school (Arcane Empowerment).
    if (!healing) for (const auto& a : p.areaAuras) if (localAreaAuraApplies(p, a))
        if (const auto* s = c.spell(a.spellId); s && s->areaAuraProfile && a.amount)
            for (unsigned k = 0; k < 3; ++k) if (((a.effectMask >> k) & 1u) && s->areaAuraTypes[k] == 79 && (s->areaAuraMiscValues[k] & d.schoolMask))
                multiplier *= 1.f + float(a.amount) / 100.f;
    // a talent's MOD_DAMAGE_PERCENT_DONE on magic schools (SpellDamagePctDone, no class mask).
    if (!healing && p.classId >= 1 && p.classId <= 11 && validLocalTalents(p))
        for (auto [id, rank] : p.talents)
            if (const auto* s = localTalentSpell(c, id, rank); s && s->passive && s->unsupportedReason.empty() && s->passiveSchoolDonePct &&
                (s->passiveSchoolDoneMask & d.schoolMask) && (s->allowableClasses & (1u << (p.classId - 1))) && localTalentPrerequisitesReady(p, c, *s))
                multiplier *= 1.f + float(s->passiveSchoolDonePct) / 100.f;
    // a talent's MOD_HEALING_DONE_PERCENT (Purification): GetTotalAuraMultiplier, no class mask.
    if (healing && p.classId >= 1 && p.classId <= 11 && validLocalTalents(p))
        for (auto [id, rank] : p.talents)
            if (const auto* s = localTalentSpell(c, id, rank); s && s->passive && s->unsupportedReason.empty() && s->passiveHealingDonePct &&
                (s->allowableClasses & (1u << (p.classId - 1))) && localTalentPrerequisitesReady(p, c, *s))
                multiplier *= 1.f + float(s->passiveHealingDonePct) / 100.f;
    // Master Shapeshifter: Moonkin Form's 48421 (arcane and nature done), Tree of Life's 48422 (healing done).
    if (!healing && (d.schoolMask & 72u)) { if (const auto pct = localMasterShapeshifterPct(p, c, {31u})) multiplier *= 1.f + float(pct) / 100.f; }
    if (healing) { if (const auto pct = localMasterShapeshifterPct(p, c, {2u})) multiplier *= 1.f + float(pct) / 100.f; }
    // Unit::ModifyAuraState's passive of AURA_STATE_HEALTH_ABOVE_75_PERCENT
    // (Blood Gorged): its MOD_DAMAGE_PERCENT_DONE holds while the state does.
    if (!healing) multiplier *= localHealthStateDoneMultiplier(p, c, d.schoolMask);
    // the shapeshift aura's own MOD_DAMAGE_PERCENT_DONE (Shadowform's shadow +15 %).
    if (!healing && p.formSpellId)
        if (const auto* form = c.spell(p.formSpellId); form && form->formId && form->unsupportedReason.empty() &&
            (form->buffDamageDoneMask & d.schoolMask) && form->buffDamageDonePct)
            multiplier *= std::max(0.f, 1.f + float(form->buffDamageDonePct) / 100.f);
    return multiplier;
}
inline uint32_t localSpellAmountWithBonus(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d,
                                          uint32_t amount, bool periodic, bool healing, int32_t victimAttackerAp = 0,
                                          int32_t doneFlat = 0, float apCoeffMod = 1.f) {
    const int64_t total = int64_t(amount) + localSpellBonusDone(p, c, d, periodic, healing, victimAttackerAp, doneFlat, apCoeffMod);
    const float done = localTimedBuffDoneMultiplier(p, c, d, healing); // 4.46
    return uint32_t(std::clamp<int64_t>(done == 1.f ? total : int64_t(float(total) * done), 0, 1000000));
}

} // namespace wowee::game
