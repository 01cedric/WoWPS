#pragma once
// the scripted absorbs of AzerothCore 4e80596: -17 Power Word: Shield
// (spell_pri_power_word_shield / _aura) and -11426 Ice Barrier
// (spell_mage_ice_barrier / _aura); 3.80 -6229 Shadow Ward
// (spell_warl_shadow_ward, the aura script alone). The aura's SCHOOL_ABSORB is
// AuraEffect::CalculateAmount's CalcValue plus the script's
// DoEffectCalcAmount bonus; the spell script's CheckCast weighs the same
// amount against an absorb of the same family and icon the target holds.
// Borrowed Time now has its producer; Focused Power (SPELL_AURA_MOD_HEALING_DONE_PERCENT) and the
// arena / battleground dampening have no producer in this realm; Reflective
// Shield and Incanter's Absorption (the AfterEffectAbsorb halves) are refused
// talents.
#include "game/local_spell_amount.hpp"
#include "game/local_spell_bonus.hpp"

#include <algorithm>
#include <cstdint>

namespace wowee::game {

/// SpellEffectInfo::CalcValue of EFFECT_0 for the caster: the base points
/// with the one die side, int32(level x RealPointsPerLevel) - the level
/// clamped to MaxLevel / BaseLevel, less max(BaseLevel, SpellLevel), in float
/// as the reference multiplies - then Unit::ApplyEffectModifiers
/// (ALL_EFFECTS, EFFECT1: Improved Power Word: Shield, Glyph of Ice Barrier),
/// truncated.
inline int32_t localScriptedAbsorbBase(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d) {
    int32_t points = int32_t(std::min<uint32_t>(d.buffAbsorb, 1000000));
    if (d.absorbPerLevel != 0.f) {
        int32_t level = int32_t(p.level);
        if (level > int32_t(d.maxLevel) && d.maxLevel > 0) level = int32_t(d.maxLevel);
        else if (level < int32_t(d.baseLevel)) level = int32_t(d.baseLevel);
        level -= int32_t(std::max<uint32_t>(d.baseLevel, d.spellLevel));
        points += int32_t(float(level) * d.absorbPerLevel);
    }
    return int32_t(localSpellEffectModifiers(p, c, d, float(points), 0));
}
/// spell_pri_power_word_shield's Twin Disciplines: GetAuraEffect(
/// SPELL_AURA_ADD_PCT_MODIFIER, SPELLFAMILY_PRIEST, 0x400000, 0, 0, caster) -
/// the first percentage modifier of the learned rank whose own
/// SpellFamilyFlags carry 0x400000 (Twin Disciplines 1-5 alone in Spell.dbc).
inline int32_t localTwinDisciplinesPct(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    if (p.dead || p.classId < 1 || p.classId > 11 || !validLocalTalents(p)) return 0;
    for (auto [id, rank] : p.talents) {
        const auto* s = localTalentSpell(c, id, rank);
        if (!s || !s->passive || !s->unsupportedReason.empty() || !(s->allowableClasses & (1u << (p.classId - 1))) ||
            s->spellFamily != 6 || !(s->spellFamilyFlags[0] & 0x400000u) || !localTalentPrerequisitesReady(p, c, *s)) continue;
        for (const auto& mod : s->passiveCastModifiers)
            if (mod.active && mod.percentage) return std::clamp(mod.amount, -100, 100);
    }
    return 0;
}
/// The absorb the aura holds: CalcValue, then the script's bonus - 0.8068 x
/// SpellBaseHealingBonusDone (Power Word: Shield) or SpellBaseDamageBonusDone
/// (Ice Barrier, Shadow Ward), through ApplyEffectModifiers (not Shadow
/// Ward's), x CalculateLevelPenalty, truncated and added - then Twin
/// Disciplines' AddPct (Power Word: Shield).
inline uint32_t localScriptedAbsorbAmount(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d) {
    if (!d.scriptedAbsorb || d.scriptedAbsorb > 4) return d.buffAbsorb;
    int64_t amount = localScriptedAbsorbBase(p, c, d);
    // spell_pal_sacred_shield (4): 75 % of SpellBaseHealingBonusDone.
    float bonus = d.scriptedAbsorb == 4 ? 0.75f : 0.8068f;
    // Borrowed Time's EFFECT1 (GetDummyAuraEffect, priest icon 2899) on Power Word: Shield.
    if (d.scriptedAbsorb == 1 && !p.dead && p.classId >= 1 && p.classId <= 11 && validLocalTalents(p))
        for (auto [id, rank] : p.talents)
            if (const auto* s = localTalentSpell(c, id, rank); s && s->passive && s->unsupportedReason.empty() && s->passiveBorrowedTimeShieldPct &&
                localTalentPrerequisitesReady(p, c, *s)) { bonus += float(s->passiveBorrowedTimeShieldPct) / 100.0f; break; }
    bonus *= float(localPlayerSpellPower(p, c, d.scriptedAbsorb == 1 || d.scriptedAbsorb == 4, d.schoolMask)); // 3.84 the spell's school
    if (d.scriptedAbsorb != 3) bonus = localSpellEffectModifiers(p, c, d, bonus, 0);
    bonus *= localSpellLevelPenalty(p, d);
    amount += int32_t(bonus);
    if (d.scriptedAbsorb == 1)
        if (const auto pct = localTwinDisciplinesPct(p, c)) amount += int32_t(float(amount) * float(pct) / 100.0f);
    return uint32_t(std::clamp<int64_t>(amount, 0, 1000000));
}

} // namespace wowee::game
