#pragma once
#include "game/local_aura_identity.hpp"
#include "game/local_rune_aura_snapshot.hpp"
#include "game/local_spell_amount.hpp"

namespace wowee::game {
inline bool hasLocalRuneAura(const LocalSpellDefinition& d) {
    for(const auto& effect:d.runeConversions)if(effect.active)return true;
    return false;
}
inline bool validLocalRuneAuraDefinition(const LocalSpellDefinition& d) {
    if(!hasLocalRuneAura(d)||!d.unsupportedReason.empty()||d.passive||!d.buffSelfOnly||
       !d.durationMs||d.durationMs>600000||d.indefiniteDuration||d.areaKind||
       d.proc.effect!=LocalProcEffect::None||d.maxAuraStacks!=1||
       (d.spellFamilyFlags!=std::array<uint32_t,3>{}&&d.spellFamily!=15)||
       (d.resourceType!=5&&d.resourceType!=6&&d.resourceType!=255&&!(d.resourceType==kLocalHealthPower&&d.bloodTapRunicPower)))return false; // 4.104 Blood Tap's health cost
    for(const auto& effect:d.runeConversions)if(effect.active&&
        (uint8_t(effect.from)>=uint8_t(LocalRuneType::Death)||effect.count>6))return false;
    return true;
}
inline LocalRuneConversionState localPlayerRuneState(const LocalRealmPlayer& p) {
    return {p.runeTypes,p.runeOwners};
}
inline std::optional<LocalStatAura> prepareLocalRuneAuraSnapshot(const LocalRealmPlayer& p,
        const LocalWorldContent& c,const LocalSpellDefinition& d,uint32_t duration) {
    if(p.classId!=6||!validLocalRuneAuraDefinition(d)||!duration||duration>600000)return {};
    LocalStatAura a;a.hasRuneAuraSnapshot=true;a.applicationDurationMs=duration;
    for(size_t effect=0;effect<3;++effect)if(d.runeConversions[effect].active) {
        const auto amount=localSpellEffectModifiers(p,c,d,float(d.runeConversions[effect].count),uint8_t(effect));
        if(!std::isfinite(amount)||amount<0||amount>=7)return {};
        a.runeAuraCounts[effect]=uint8_t(amount);
    }
    return a;
}
// Save54 never admitted modified rune profiles. Its mask-free legacy rows
// hydrate authored values only, not newly calculated talent/glyph amounts.
inline bool hydrateLegacyLocalRuneAura(LocalStatAura& a,const LocalSpellDefinition& d) {
    if(a.hasRuneAuraSnapshot)return validLocalRuneAuraSnapshot(a);
    if(a.applicationDurationMs||!validLocalRuneAuraSnapshot(a)||!validLocalRuneAuraDefinition(d)||
       d.spellFamilyFlags!=std::array<uint32_t,3>{}||a.remainingMs>d.durationMs)return false;
    a.hasRuneAuraSnapshot=true;a.applicationDurationMs=d.durationMs;
    for(size_t effect=0;effect<3;++effect)if(d.runeConversions[effect].active)a.runeAuraCounts[effect]=d.runeConversions[effect].count;
    return true;
}
inline bool localRuneAuraAlive(const LocalRealmPlayer& p,const LocalStatAura& aura,
                               const LocalSpellDefinition& d) {
    return p.classId==6&&aura.remainingMs&&validLocalRuneAuraSnapshot(aura)&&
        (aura.hasRuneAuraSnapshot?aura.remainingMs<=aura.applicationDurationMs:
            d.spellFamilyFlags==std::array<uint32_t,3>{}&&aura.remainingMs<=d.durationMs)&&aura.applicationGeneration&&
        aura.mapId==p.mapId&&aura.instanceId==p.instanceId&&
        (!aura.casterGuid||aura.casterGuid==p.guid)&&validLocalRuneAuraDefinition(d)&&
        ((!p.dead&&p.health)||d.deathPersistent);
}
// Removal is token-specific and never refills timers/grace. This also catches
// vector erasure, cancellation, rank replacement and an expired zero-duration
// slot before it has been compacted by the ordinary aura sweep.
inline bool reconcileLocalRuneAuraOwners(LocalRealmPlayer& p,const LocalWorldContent& c) {
    auto state=localPlayerRuneState(p);
    if(!validLocalRuneConversions(state))return false;
    bool changed=false;
    for(const auto owner:p.runeOwners)if(owner.effectToken&&!owner.passive) { // 4.824 a passive talent's runes leave by its own timer
        bool alive=false;
        for(const auto& aura:p.statAuras)if(const auto* d=c.spell(aura.spellId);
            d&&!owner.passive&&owner.convertRuneAura&&localRuneAuraAlive(p,aura,*d))
            for(size_t effect=0;effect<3;++effect)
                if(d->runeConversions[effect].active&&aura.runeEffectTokens[effect]==owner.effectToken)alive=true;
        if(!alive)changed=removeLocalRuneConversion(state,owner.effectToken)!=0||changed;
    }
    p.runeTypes=state.types;p.runeOwners=state.owners;
    return changed;
}
// A token records REAL application even if no matching rune was ready. A
// refresh preserves it and cannot convert another rune later for free.
inline bool updateLocalRuneAuras(LocalRealmPlayer& p,const LocalWorldContent& c) {
    bool changed=reconcileLocalRuneAuraOwners(p,c);
    auto state=localPlayerRuneState(p);
    if(p.classId!=6||!validLocalRunes(p.runeCooldownMs)||!validLocalRuneConversions(state))return changed;
    for(auto& aura:p.statAuras) {
        const auto* d=c.spell(aura.spellId);
        if(!d||!validLocalRuneAuraDefinition(*d)||!aura.remainingMs)continue;
        if(!hydrateLegacyLocalRuneAura(aura,*d))continue;
        ensureLocalAuraApplication(aura);
        if(!localRuneAuraAlive(p,aura,*d))continue;
        for(size_t effect=0;effect<3;++effect)if(d->runeConversions[effect].active&&!aura.runeEffectTokens[effect]) {
            const auto token=nextLocalAuraApplication();aura.runeEffectTokens[effect]=token;
            const auto converted=applyLocalRuneConversion(p.classId,p.runeCooldownMs,state,
                d->runeConversions[effect].from,LocalRuneType::Death,aura.runeAuraCounts[effect],
                {token,false,true});
            changed=(converted&&*converted)||changed;
        }
    }
    p.runeTypes=state.types;p.runeOwners=state.owners;
    return changed;
}
inline bool consumeLocalAuraRunes(LocalRealmPlayer& p,const LocalWorldContent& c,
                                  uint8_t selected,bool didHit) {
    auto state=localPlayerRuneState(p);
    const auto spent=spendLocalConvertedRunes(p.runeCooldownMs,state,selected,didHit,&p.runeGraceMs);
    if(!spent)return false;
    p.runeTypes=state.types;p.runeOwners=state.owners;
    // Player::GetRuneBaseCooldown: each MOD_POWER_REGEN_PERCENT of POWER_RUNE on the rune's base type scales the
    // cooldown (x (100 - amount) / 100); a missed rune keeps RUNE_MISS_COOLDOWN.
    if(didHit)for(uint8_t i=0;i<6;++i)if(selected&(1u<<i))
        for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
            if(const auto* d=c.spell(aura.spellId);d&&d->buffRuneRegenPct&&d->unsupportedReason.empty()&&(d->buffRuneRegenTypeMask&(1u<<uint8_t(kLocalBaseRuneTypes[i])))) {
                const uint32_t pct=std::min<uint32_t>(aura.hasProcAmountSnapshot?aura.procAmountSnapshot:d->buffRuneRegenPct,100u);
                p.runeCooldownMs[i]=uint16_t(uint32_t(p.runeCooldownMs[i])*(100u-pct)/100u);
            }
    for(uint8_t i=0;i<spent->exhaustedCount;++i)for(auto& aura:p.statAuras)
        for(const auto token:aura.runeEffectTokens)if(token==spent->exhaustedEffects[i])aura.remainingMs=0;
    reconcileLocalRuneAuraOwners(p,c);
    return true;
}
}
