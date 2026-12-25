#pragma once
#include "game/local_talents.hpp"
namespace wowee::game {
// Form bonuses derive from the current allocation; no persisted multiplier or
// helper aura survives rank replacement, reset, death or leaving a form.
inline bool localFeralTalentReady(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition* d) {
    return p.classId==11&&!p.dead&&validLocalTalents(p)&&d&&d->passive&&d->unsupportedReason.empty()&&
        (d->allowableClasses&1024u)&&localTalentPrerequisitesReady(p,c,*d);
}
inline bool localDruidFeralForm(const LocalRealmPlayer& p) {
    const auto* f=localActiveForm(p);return f&&f->clazz==11&&(f->form==1||f->form==5||f->form==8);
}
// any class's MOD_BASE_RESISTANCE_PCT on armor (Thick Hide, Toughness).
inline float localTalentEquipmentArmorMultiplier(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    float multiplier=1.f;
    // a worn meta gem's MOD_BASE_RESISTANCE_PCT of armour (Austere Earthsiege: 2 %).
    if(!p.dead)forEachLocalItemEnchantAmount(p,142,1u,[&](int32_t pct){multiplier*=1.f+float(pct)/100.f;});
    if(p.dead||p.classId<1||p.classId>11||!validLocalTalents(p))return multiplier;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveEquipmentArmorPct&&
                                   (d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d)) {
        // a Stances-bound rank only in its form (Improved Tree of Life).
        if(d->passiveRequiredForms){const auto* f=localActiveForm(p);if(!f||f->form<1||f->form>32||!(d->passiveRequiredForms&(1u<<(f->form-1))))continue;}
        multiplier*=1.f+float(d->passiveEquipmentArmorPct)/100.f;
    }
    // HandleAuraModShapeshift: in Bear / Dire Bear Form Survival of the Fittest casts 62069
    // (MOD_BASE_RESISTANCE_PCT armor, Stances 144) with the talent's EFFECT2 value.
    if(const auto* f=localActiveForm(p);f&&f->clazz==11&&(f->form==5||f->form==8))
        for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveBearItemArmorPct&&
                                       (d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d))
            multiplier*=1.f+float(d->passiveBearItemArmorPct)/100.f;
    return multiplier;
}
inline uint32_t localFeralCritPct(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(!localDruidFeralForm(p))return 0;
    uint32_t amount=0;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);localFeralTalentReady(p,c,d))
        amount+=d->passiveFeralCritPct;
    amount+=uint32_t(localMasterShapeshifterPct(p,c,{1u})); // 4.642 Master Shapeshifter's 48420 in Cat Form
    return std::min(100u,amount);
}
inline uint32_t localFeralDodgePct(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(!localDruidFeralForm(p))return 0;
    const auto* f=localActiveForm(p);
    uint32_t amount=0;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);localFeralTalentReady(p,c,d))
        amount+=d->passiveFeralDodgePct+((f->form==5||f->form==8)?d->passiveBearDodgePct:0u); // 4.586
    return std::min(100u,amount);
}
inline float localFormRunPercent(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t slowPercent=100) {
    const auto* f=localActiveForm(p);
    if(!f||f->clazz!=11||f->form!=1)return localFormRunPercent(p,slowPercent);
    uint32_t bonus=0;
    for(auto [id,rank]:p.talents)if(const auto* d=localTalentSpell(c,id,rank);localFeralTalentReady(p,c,d))
        bonus=std::max(bonus,uint32_t(d->passiveCatRunPct));
    // Aura31 uses the strongest positive movement increase, followed by slows.
    return (100.f+bonus)*std::min(slowPercent,100u)/100.f;
}
}
