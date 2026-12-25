#pragma once
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

// P03/D2: raid area auras as a real emitter/recipient pair.
//
// Reference: AzerothCore 9c416aaacb5537636abb13c80f55a88947838e33.
//   SharedDefines.h:831  SPELL_EFFECT_APPLY_AREA_AURA_RAID (65).
//   SpellAuras.cpp UnitAura::FillTargetMap / Aura::UpdateTargetMap - one Aura on
//                        the caster produces many AuraApplications; the caster's
//                        own application is unconditional.
//   Unit.cpp::IsHighestExclusiveAuraEffect (4311-4348), :4329 - an area aura is
//                        never removed from its original owner, because that
//                        cancels the whole aura. Emitter and derived application
//                        are therefore two different records, not one.
//   SpellAuras.cpp:532-576 IsPaladinAuraDominant / GetDominantOtherSameSpellApp -
//                        many sources coexist on one recipient and only the
//                        strongest keeps its effects; the loser's application
//                        stays alive with an empty effect mask.
//   SpellInfo.cpp:1449-1466, :2201-2203 - SPELL_SPECIFIC_AURA exclusivity per
//                        caster, keyed on SpellFamilyFlags[2] & 0x20.
//   Unit.cpp::DealMeleeDamage (2126-2128) -> DealDamageShieldDamage (2131-2183) -
//                        aura 15 does NOT retaliate through the proc path, and
//                        :2181 credits the RECIPIENT as the damage source.
//
// Scope is deliberately bounded and stated in the source audit:
// this is the caster-anchored, fixed-radius, indefinite raid-aura shape only.
// Persistent area auras (effect 27), channels and effect 35 as a class stay
// rejected and remain P08. 3.82 adds the totems' own raid auras
// (local_totem_import.hpp), whose emitter is the totem, not a player.
namespace wowee::game {

/// Bounds. An emitter is one active area aura the owner projects; a recipient
/// holds one derived application per distinct source.
inline constexpr size_t kLocalMaxAreaAuraEmitters = 4;
/// 3.82 sixteen: a shaman's four totems each add one per recipient beside the
/// paladin auras (LAN120).
inline constexpr size_t kLocalMaxAreaAuraApplications = 16;
/// The reviewed shape carries three source effects at most.
inline constexpr uint8_t kLocalAreaAuraEffectMaskAll = 0x7;
/// SpellRadius.dbc records above this are not part of the reviewed shape.
inline constexpr float kLocalAreaAuraMaxRadius = 100.0f;
/// 3.82 a totem's own raid aura (its creature spell 0, local_totem_import.hpp):
/// the totem is the emitter and it lives as long as the totem does.
inline constexpr uint8_t kLocalAreaAuraProfileTotem = 5;
/// Reconciliation cadence. The reference reconciles on every aura update; this
/// ruleset recomputes on a fixed interval and on every emitter change.
inline constexpr uint32_t kLocalAreaAuraReconcileMs = 500;

inline bool validLocalAreaAuraEmitter(const LocalAreaAuraEmitter& e) {
    return e.spellId && e.effectMask && !(e.effectMask & ~kLocalAreaAuraEffectMaskAll) &&
           e.amount <= 100000 && e.instanceId <= 65535;
}

inline bool validLocalAreaAuraEmitters(const std::vector<LocalAreaAuraEmitter>& rows) {
    if (rows.size() > kLocalMaxAreaAuraEmitters) return false;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (!validLocalAreaAuraEmitter(rows[i])) return false;
        // SpellInfo::IsAuraExclusiveBySpecificPerCasterWith: one specific aura
        // per caster. Two emitters of the same spell are never both live.
        for (size_t j = 0; j < i; ++j) if (rows[i].spellId == rows[j].spellId) return false;
    }
    return true;
}

inline bool validLocalAreaAuraApplications(const std::vector<LocalAreaAuraApplication>& rows) {
    if (rows.size() > kLocalMaxAreaAuraApplications) return false;
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& a = rows[i];
        if (!a.spellId || !a.emitterGuid || (a.effectMask & ~kLocalAreaAuraEffectMaskAll)) return false;
        if (a.effective && !a.effectMask) return false;
        if (a.amount > 100000 || a.instanceId > 65535) return false;
        // One application per (source, spell): a second is the same source twice.
        for (size_t j = 0; j < i; ++j)
            if (rows[i].emitterGuid == rows[j].emitterGuid && rows[i].spellId == rows[j].spellId) return false;
    }
    return true;
}

/// SPELL_SPECIFIC_AURA exclusivity key. The reference derives it from the spell
/// family and family flags (SpellInfo.cpp:2201-2203), not from the spell id, so
/// every rank of one aura shares a key and two different auras do not.
struct LocalAreaAuraGroup {
    uint32_t family = 0;
    std::array<uint32_t, 3> familyFlags{};
    bool operator==(const LocalAreaAuraGroup&) const = default;
};

inline LocalAreaAuraGroup localAreaAuraGroup(const LocalSpellDefinition& d) {
    return {d.spellFamily, d.spellFamilyFlags};
}

/// SpellAuras.cpp:532-576 IsPaladinAuraDominant, in source order: larger
/// absolute primary amount wins; then the recipient's own self-cast aura; then
/// the lower caster GUID. Returns true when `candidate` beats `incumbent`.
inline bool localAreaAuraDominates(const LocalAreaAuraApplication& candidate,
                                   const LocalAreaAuraApplication& incumbent,
                                   uint64_t recipientGuid) {
    if (candidate.amount != incumbent.amount) return candidate.amount > incumbent.amount;
    const bool candidateSelf = candidate.emitterGuid == recipientGuid;
    const bool incumbentSelf = incumbent.emitterGuid == recipientGuid;
    if (candidateSelf != incumbentSelf) return candidateSelf;
    return candidate.emitterGuid < incumbent.emitterGuid;
}

/// The strongest effective damage-shield amount a recipient currently carries.
/// Zero when it holds none: an application whose effects were stripped by a
/// dominant neighbour retaliates for nothing.
inline uint32_t localAreaAuraShieldAmount(const std::vector<LocalAreaAuraApplication>& rows,
                                          uint32_t mapId, uint32_t instanceId) {
    uint32_t best = 0;
    for (const auto& a : rows)
        if (a.effective && (a.effectMask & 1) && a.mapId == mapId && a.instanceId == instanceId)
            best = std::max(best, a.amount);
    return best;
}

/// 3.50 the effect-zero aura type an admitted emitter's applications carry:
/// 15 (the damage shield), 22 (armor) or 143 (exclusive resistance); zero for
/// anything else.
inline uint8_t localAreaAuraType(const LocalSpellDefinition& d) {
    return d.areaAuraProfile && (d.areaAuraEffectMask & 1) ? d.areaAuraTypes[0] : 0;
}
/// The application's own source is the recipient's position in the world: a
/// derived row of another map or instance, or on a dead recipient, is nothing.
inline bool localAreaAuraApplies(const LocalRealmPlayer& p, const LocalAreaAuraApplication& a) {
    return !p.dead && a.effective && (a.effectMask & 1) && a.mapId == p.mapId && a.instanceId == p.instanceId;
}
/// AuraEffect::HandleAuraModResistance on armor (Devotion Aura: aura 22,
/// EffectMiscValue 1): every effective application adds its amount to the
/// armor's TOTAL_VALUE.
inline int64_t localAreaAuraArmor(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    int64_t total = 0;
    for (const auto& a : p.areaAuras)
        if (localAreaAuraApplies(p, a))
            if (const auto* d = c.spell(a.spellId); d && localAreaAuraType(*d) == 22 && d->areaAuraMiscValues[0] == 1)
                total += a.amount;
    return total;
}
/// AuraEffect::HandleAuraModResistanceExclusive (aura 143: the paladin
/// resistance auras, Aspect of the Wild): the highest effective amount on each
/// magic school of the mask, schools 1..6 at indices 0..5. The caller takes the
/// highest across every exclusive source (Unit::GetMaxPositiveAuraModifierByMiscMask).
inline std::array<int64_t, 6> localAreaAuraExclusiveResistances(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    std::array<int64_t, 6> out{};
    for (const auto& a : p.areaAuras)
        if (localAreaAuraApplies(p, a))
            if (const auto* d = c.spell(a.spellId); d && localAreaAuraType(*d) == 143)
                for (unsigned school = 1; school < 7; ++school)
                    if ((d->areaAuraMiscValues[0] >> school) & 1u)
                        out[school - 1] = std::max<int64_t>(out[school - 1], a.amount);
    return out;
}
/// 4.72 SPELL_AURA_REDUCE_PUSHBACK from an area aura (Concentration Aura, misc
/// 127): Spell::Delayed / DelayedChannel read GetTotalAuraModifier, the sum of
/// every effective application's amount.
inline uint32_t localAreaAuraPushbackReduction(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    int64_t total = 0;
    for (const auto& a : p.areaAuras)
        if (localAreaAuraApplies(p, a))
            if (const auto* d = c.spell(a.spellId); d && (localAreaAuraType(*d) == 149 || d->auraMasteryPct)) // 4.349 64364
                total += a.amount;
    return uint32_t(std::clamp<int64_t>(total, 0, 100));
}
// Unit::ModifyAuraState's health states for a known passive of CasterAuraState
// AURA_STATE_HEALTH_ABOVE_75_PERCENT (23) or AURA_STATE_HEALTHLESS_35_PERCENT (13, 4.320):
// the passive holds while the state does.
inline bool localHealthStateReady(const LocalRealmPlayer& p, const LocalSpellDefinition& s) {
    if (p.dead || !p.health) return false;
    if (s.casterAuraState == 23) return uint64_t(p.health) * 100 > uint64_t(p.maxHealth) * 75;
    if (s.casterAuraState == 13) return uint64_t(p.health) * 100 < uint64_t(p.maxHealth) * 35;
    return true;
}
inline bool localHealthStatePassive(const LocalSpellDefinition& s) {
    return s.passive && (s.casterAuraState == 23 || s.casterAuraState == 13) && s.unsupportedReason.empty();
}
inline float localHealthStateDoneMultiplier(const LocalRealmPlayer& p, const LocalWorldContent& c, uint32_t schoolMask) {
    float multiplier = 1.f;
    for (const auto id : p.knownSpells)
        if (const auto* s = c.spell(id); s && localHealthStatePassive(*s) && (s->buffDamageDoneMask & schoolMask) && s->buffDamageDonePct &&
            localHealthStateReady(p, *s))
            multiplier *= std::max(0.f, 1.f + float(s->buffDamageDonePct) / 100.f);
    return multiplier;
}
inline float localHealthStateTakenMultiplier(const LocalRealmPlayer& p, const LocalWorldContent& c) {
    float multiplier = 1.f;
    for (const auto id : p.knownSpells)
        if (const auto* s = c.spell(id); s && localHealthStatePassive(*s) && s->buffDamageTakenPct && localHealthStateReady(p, *s))
            multiplier *= std::max(0.f, 1.f + float(s->buffDamageTakenPct) / 100.f);
    return multiplier;
}
}
