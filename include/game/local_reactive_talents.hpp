#pragma once
#include "game/local_proc_talents.hpp"
#include "game/local_progression_modifiers.hpp"
#include "game/local_stat_auras.hpp" // 4.1747 localStatAuraEffectAmount (the tests that include this header alone failed to build)
namespace wowee::game {
inline bool localTimedDamageTalentReady(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& d) {
    if(!d.physicalDamageDonePct&&!d.damageTakenPct)return true;
    if(p.classId!=1||!validLocalTalents(p)||!d.talentId||!validLocalProc(d)||!d.unsupportedReason.empty())return false;
    return std::any_of(p.talents.begin(),p.talents.end(),[&](const auto& t){
        return t.first==d.talentId&&t.second==d.talentRank&&localTalentPrerequisitesReady(p,c,d);
    });
}
inline float localTimedDamageMultiplier(const LocalRealmPlayer& p,const LocalWorldContent& c,bool taken) {
    if(p.dead||!p.health)return 1.f;
    float value=1.f;
    for(const auto& aura:p.statAuras) {
        const auto* d=c.spell(aura.spellId);
        if(!aura.remainingMs||aura.mapId!=p.mapId||aura.instanceId!=p.instanceId||aura.casterGuid!=p.guid||
           !d||aura.remainingMs>d->durationMs||!localTimedDamageTalentReady(p,c,*d))continue;
        const auto percent=taken?d->damageTakenPct:d->physicalDamageDonePct;
        value*=1.f+float(percent)/100.f;
    }
    // AuraEffect::HandleModDamagePercentDone on the physical school of a
    // timed buff (Divine Shield, Avenging Wrath): TOTAL_PCT of the weapon damage.
    int32_t exclusiveDone=0; // 4.822 spell group 1056: the highest of its auras alone
    // Sanctified Retribution's 63531 (EFFECT2, every school), the paladin's modifier in the snapshot's low byte.
    if(!taken)for(const auto& aura:p.statAuras)if(aura.spellId==63531&&aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId&&aura.hasProcAmountSnapshot)
        value*=1.f+float(aura.procAmountSnapshot&0xffu)/100.f;
    if(!taken)for(const auto& aura:p.statAuras) {
        const auto* d=c.spell(aura.spellId);
        if(!aura.remainingMs||aura.mapId!=p.mapId||aura.instanceId!=p.instanceId||!d||!d->buffDamageDonePct||!(d->buffDamageDoneMask&1u))continue;
        if(d->buffDamageDoneGroup==1056){exclusiveDone=std::max<int32_t>(exclusiveDone,d->buffDamageDonePct);continue;}
        value*=std::max(0.f,1.f+float(localStatAuraEffectAmount(aura,*d,d->buffDamageDonePct,false)*std::max<int32_t>(1,std::min(aura.stacks,d->maxAuraStacks))+
            (d->viperManaProc&&(!aura.casterGuid||aura.casterGuid==p.guid)?localTalentCastModifier(p,c,*d,12,false):0)/* 4.799 Aspect Mastery */)/100.f); // 4.390; 4.538 times the stacks its ALL_EFFECTS snapshot (Glyphs of Savage Roar, Hunger for Blood)
    }
    // King of the Jungle's 51185 (MOD_DAMAGE_PERCENT_DONE physical) while the druid's Enrage lasts.
    if(!taken&&p.classId==11&&validLocalTalents(p)&&std::any_of(p.statAuras.begin(),p.statAuras.end(),[&](const auto& a){
        const auto* d=a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId?c.spell(a.spellId):nullptr;return d&&d->buffBearEnrageArmor&&d->unsupportedReason.empty();}))
        for(auto [tid,rank]:p.talents)if(const auto* s=localTalentSpell(c,tid,rank);s&&s->passiveKotjEnragePct&&s->unsupportedReason.empty()&&localTalentPrerequisitesReady(p,c,*s))
            {value*=1.f+float(s->passiveKotjEnragePct)/100.f;break;}
    // a raid aura's MOD_DAMAGE_PERCENT_DONE on the physical school (Arcane Empowerment).
    if(!taken)for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile&&a.amount)
            for(unsigned k=0;k<3;++k)if(((a.effectMask>>k)&1u)&&d->areaAuraTypes[k]==79&&(d->areaAuraMiscValues[k]&1u)) {
                const auto groups=localSpellGroupsOf(d->firstRankSpell?d->firstRankSpell:d->id);
                if(std::find(groups.begin(),groups.end(),1056u)!=groups.end())exclusiveDone=std::max<int32_t>(exclusiveDone,int32_t(a.amount));
                else value*=1.f+float(a.amount)/100.f;
            }
    if(exclusiveDone)value*=1.f+float(exclusiveDone)/100.f;
    if(!taken)value*=localHealthStateDoneMultiplier(p,c,1u); // 4.319 Blood Gorged on the weapon
    if(taken)value*=localHealthStateTakenMultiplier(p,c); // 4.320 Fiery Payback
    // Unit::SpellDamageBonusTaken / MeleeDamageBonusTaken's
    // MOD_DAMAGE_PERCENT_TAKEN of a timed self buff (Shield Wall), whoever cast it.
    bool damageReduction=false; // 4.813 68066 once
    if(taken)for(const auto& aura:p.statAuras) {
        const auto* d=c.spell(aura.spellId);
        if(!aura.remainingMs||aura.mapId!=p.mapId||aura.instanceId!=p.instanceId||!d)continue;
        if(d->damageReductionAura&&std::exchange(damageReduction,true))continue;
        int32_t pct=d->buffDamageTakenPct;
        if(d->id==70940&&aura.hasProcAmountSnapshot)pct=-int32_t(std::min<uint32_t>(aura.procAmountSnapshot,100)); // 4.825 the trigger's value
        // spell_dk_icebound_fortitude: Glyph of Icebound Fortitude (58625) holds it at -40 % or lower.
        if(d->id==48792&&localGlyphAuraActive(p,c,58625))pct=std::min(pct,-40);
        // spell_pal_hand_of_salvation: Glyph of Salvation (63225) on the paladin's own Hand: -20 %.
        if(d->salvationThreatPct&&(!aura.casterGuid||aura.casterGuid==p.guid)&&localGlyphAuraActive(p,c,63225))pct-=20;
        // Improved Frost Presence's SPELLMOD_EFFECT3 on Frost Presence's own MOD_DAMAGE_PERCENT_TAKEN.
        // (GetTotalSpellMod sums it; the generic reader clamps EFFECT3 at zero, so the rank's amount is read here.)
        if(d->id==48263&&!p.dead&&p.classId==6&&validLocalTalents(p))
            for(auto [tid,rank]:p.talents)if(const auto* s=localTalentSpell(c,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
                s->passiveImpFrostPresenceStaminaPct&&localTalentPrerequisitesReady(p,c,*s)){pct+=s->passiveCastModifiers[1].amount;break;}
        // Aspect Mastery: SPELLMOD_EFFECT2 -5 on her own Aspect of the Monkey / Dragonhawk's zero MOD_DAMAGE_PERCENT_TAKEN.
        if(d->buffDodgePct&&d->spellFamily==9&&(!aura.casterGuid||aura.casterGuid==p.guid)&&p.classId==3)pct+=localTalentCastModifier(p,c,*d,12,false);
        if(!pct)continue;
        pct*=std::max<int32_t>(1,std::min(aura.stacks,d->maxAuraStacks)); // 4.540 the amount times the stacks (Natural Perfection)
        value*=std::max(0.f,1.f+float(pct)/100.f);
    }
    // the self channel's MOD_DAMAGE_PERCENT_TAKEN while it lasts (Army of the Dead).
    if(taken&&p.castChanneling&&p.castingSpellId)
        if(const auto* d=c.spell(p.castingSpellId);d&&d->channelDamageTakenPct&&d->unsupportedReason.empty())
            value*=std::max(0.f,1.f+float(d->channelDamageTakenPct)/100.f);
    return value;
}
inline uint32_t localReactiveDamageAmount(uint32_t amount,float multiplier) {
    return std::isfinite(multiplier)&&multiplier>0?
        uint32_t(std::clamp(float(amount)*multiplier,0.f,1000000.f)):0;
}
inline uint32_t localPhysicalDamageAfterTalents(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t amount) {
    return localReactiveDamageAmount(amount,localTalentPhysicalDamageMultiplier(p,c)*localTimedDamageMultiplier(p,c,false));
}
// Death Wish aura 87 has all-school mask 127. The caller supplies the actual
// damage producer's ordering before armor, block and absorption.
inline uint32_t localIncomingDamageAfterTalents(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t amount) {
    return localReactiveDamageAmount(amount,localTimedDamageMultiplier(p,c,true));
}
}
