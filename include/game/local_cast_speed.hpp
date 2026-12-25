#pragma once
// UNIT_MOD_CAST_SPEED of a character (AzerothCore 4e80596): every
// casting-speed term multiplies the field (Unit::ApplyCastTimePercentMod,
// Unit.cpp:13481-13491: a positive amount by 100 / (100 + amount), a negative
// one by (100 + |amount|) / 100), and the field reaches the cast time
// (Unit::ModSpellCastTime, Unit.cpp:11717-11748) and the global cooldown
// (Spell::TriggerGlobalCooldown, Spell.cpp:8969-9005).
//
// The terms this build carries: the creature debuffs' MOD_CASTING_SPEED_NOT_STACK
// view (2.37, the strongest), a totem's raid aura of it (Wrath of Air
// Totem) and, 3.85, CR_HASTE_SPELL from the equipment (Player::ApplyRatingMod,
// Player.cpp:5438-5441).
#include "game/local_area_aura.hpp"
#include "game/local_melee.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_talents.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

namespace wowee::game {

/// SpellAuraDefines.h: SPELL_AURA_MOD_CASTING_SPEED_NOT_STACK (65).
inline constexpr uint8_t kLocalAuraModCastingSpeedNotStack = 65;
/// SharedDefines.h: MIN_GCD 1000, MAX_GCD 1500; StartRecoveryCategory 133 (the
/// global cooldown's category).
inline constexpr uint32_t kLocalMinGlobalCooldown = 1000, kLocalMaxGlobalCooldown = 1500, kLocalGlobalCooldownCategory = 133;

/// AuraEffect::HandleModCastingSpeed (SpellAuraEffects.cpp:4738-4760) of a
/// totem's raid aura: each effective application multiplies the field by
/// 100 / (100 + amount); of one EXCLUSIVE_SAME_EFFECT group only the strongest
/// (GetHighestExclusiveSameEffectSpellGroupValue). An amount of 1000 or more
/// is an instant-cast marker the decoder does not admit.
inline float localAreaCastSpeedFactor(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    float factor = 1.f;
    std::array<std::pair<uint32_t, int64_t>, kLocalMaxAreaAuraApplications> groups{};
    size_t count = 0;
    for (const auto& a : p.areaAuras) if (localAreaAuraApplies(p, a))
        if (const auto* d = c.spell(a.spellId); d && d->areaAuraProfile)
            for (unsigned k = 0; k < 3; ++k)
                if (((a.effectMask >> k) & 1u) && d->areaAuraTypes[k] == kLocalAuraModCastingSpeedNotStack && a.amount && a.amount < 1000) {
                    const auto group = localAuraSameEffectGroup(*d, kLocalAuraModCastingSpeedNotStack);
                    if (!group) { factor *= 100.f / (100.f + float(a.amount)); continue; }
                    size_t i = 0; while (i < count && groups[i].first != group) ++i;
                    if (i == count) { if (count >= groups.size()) continue; groups[count++] = {group, int64_t(a.amount)}; }
                    else groups[i].second = std::max<int64_t>(groups[i].second, a.amount);
                }
    for (size_t i = 0; i < count; ++i) factor *= 100.f / (100.f + float(groups[i].second));
    return factor;
}
/// The character's UNIT_MOD_CAST_SPEED: 1 with nothing on it.
inline float localPlayerModCastSpeed(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    float factor = 1.f;
    if (const auto rating = localSpellHasteRatingPct(p, c); rating > 0.f) factor *= 100.f / (100.f + rating);
    if (const auto pct = localPlayerViewModifiers(p, 0).castSpeedPct)
        factor *= pct < 0 ? (100.f + float(-pct)) / 100.f : 100.f / (100.f + float(pct));
    // a creature view's HASTE_SPELLS (Spell Disruption 29310), read through its spell: ApplyCastTimePercentMod per
    // aura, the factors multiply.
    for (const auto& a : p.harmfulAuras) if (const auto* d = c.spell(a.spellId); d && d->npcPlayerSpellHastePct) {
        const int32_t pct = int32_t(d->npcPlayerSpellHastePct) * std::max<int32_t>(1, a.stacks);
        factor *= pct < 0 ? (100.f + float(-pct)) / 100.f : 100.f / (100.f + float(pct));
    }
    // a timed buff's MOD_CASTING_SPEED_NOT_STACK (Bloodlust, Heroism).
    for (const auto& a : p.statAuras) if (a.remainingMs && a.mapId == p.mapId && a.instanceId == p.instanceId)
        if (const auto* d = c.spell(a.spellId); d && d->buffCastSpeedPct > 0 && d->buffCastSpeedPct < 1000 && d->unsupportedReason.empty())
            factor *= 100.f / (100.f + float(d->buffCastSpeedPct));
    // Swift Retribution's 63531 (MELEE_SLOW also scales the casting speed).
    for (const auto& a : p.statAuras) if (a.spellId == 63531 && a.remainingMs && a.mapId == p.mapId && a.instanceId == p.instanceId && a.hasProcAmountSnapshot)
        factor *= 100.f / (100.f + float((a.procAmountSnapshot >> 8) & 0xffu));
    // a talent's MOD_CASTING_SPEED_NOT_STACK (Netherwind Presence): no exclusive spell group, one factor each.
    if (!p.dead && p.classId >= 1 && p.classId <= 11 && validLocalTalents(p))
        for (auto [id, rank] : p.talents)
            if (const auto* s = localTalentSpell(c, id, rank); s && s->passive && s->unsupportedReason.empty() && s->passiveCastSpeedPct &&
                (s->allowableClasses & (1u << (p.classId - 1))) && localTalentPrerequisitesReady(p, c, *s))
                factor *= 100.f / (100.f + float(s->passiveCastSpeedPct));
    return factor * localAreaCastSpeedFactor(p, c);
}
/// SpellInfo::CalcCastTime -> Unit::ModSpellCastTime after the talents'
/// SPELLMOD_CASTING_TIME (localSpellCastTime): a MAGIC spell's cast time times
/// the field; a NONE spell's only with SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC;
/// MELEE none; RANGED its ranged attack speed (the caller's
/// localRangedHastedCastTime). int32(float(castTime) x field).
inline uint32_t localPlayerHastedCastTime(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d, uint32_t castTimeMs) {
    if (!castTimeMs) return 0;
    const bool hasted = d.sourceDamageClass == 1 || (d.sourceDamageClass == 0 && d.sourceHasteAffectsPeriodic);
    if (!hasted) return castTimeMs;
    const float factor = localPlayerModCastSpeed(p, c);
    if (factor == 1.f) return castTimeMs;
    // (a cast never becomes instant by it: 1 ms at least, as 2.37 kept it)
    return uint32_t(std::clamp<int64_t>(int64_t(float(castTimeMs) * factor), 1, 3600000));
}
/// 3.85 a spell of SPELL_ATTR5_SPELL_HASTE_AFFECTS_PERIODIC (every channel):
/// its duration after SPELLMOD_DURATION (Spell::handle_immediate, Spell.cpp:
/// 4100-4114; Spell::DoSpellHitOnUnit's aura, :3199-3201) and its periodic
/// amplitude (AuraEffect::CalculatePeriodic, SpellAuraEffects.cpp:640-652),
/// int32(value x UNIT_MOD_CAST_SPEED). No aura of SPELL_AURA_PERIODIC_HASTE
/// is admitted, so the attribute is the whole condition.
inline uint32_t localPlayerHastedPeriodic(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d, uint32_t valueMs) {
    if (!valueMs) return valueMs;
    // or an active glyph's SPELL_AURA_PERIODIC_HASTE affecting the spell.
    bool hasted = d.sourceHasteAffectsPeriodic;
    if (!hasted && d.spellFamily) forEachLocalGlyphPassive(p, c, [&](const LocalSpellDefinition& g) {
        if (g.spellFamily == d.spellFamily) for (unsigned k = 0; k < 3; ++k) if (g.periodicHasteMask[k] & d.spellFamilyFlags[k]) hasted = true; });
    if (!hasted) return valueMs;
    const float factor = localPlayerModCastSpeed(p, c);
    if (factor == 1.f) return valueMs;
    return uint32_t(std::clamp<int64_t>(int64_t(float(valueMs) * factor), 1, 3600000));
}
/// Spell::TriggerGlobalCooldown: StartRecoveryTime within MIN_GCD..MAX_GCD
/// takes the SPELLMOD_GLOBAL_COOLDOWN (localSpellGlobalCooldown) and, for the
/// global cooldown's category 133 at exactly 1500 ms, a spell neither MELEE nor
/// RANGED, not USES_RANGED_SLOT and not IS_ABILITY, the field; then it is kept
/// within MIN_GCD..MAX_GCD. Any other StartRecoveryTime is taken as it is.
inline uint32_t localPlayerHastedGlobalCooldown(const LocalRealmPlayer& p, const LocalWorldContent& c, const LocalSpellDefinition& d) {
    auto gcd = localSpellGlobalCooldown(p, c, d);
    if (d.globalCooldownMs < kLocalMinGlobalCooldown || d.globalCooldownMs > kLocalMaxGlobalCooldown) return gcd;
    if (d.globalCooldownCategory == kLocalGlobalCooldownCategory && d.globalCooldownMs == kLocalMaxGlobalCooldown &&
        d.sourceDamageClass != 2 && d.sourceDamageClass != 3 && !d.sourceUsesRangedSlot && !d.sourceAbility)
        gcd = uint32_t(std::max<int64_t>(0, int64_t(float(gcd) * localPlayerModCastSpeed(p, c))));
    return std::clamp(gcd, kLocalMinGlobalCooldown, kLocalMaxGlobalCooldown);
}

} // namespace wowee::game
