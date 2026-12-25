#pragma once
#include "game/local_talents.hpp"
namespace wowee::game {
// Pinned Player::ApplySpellMod: amount percentages multiply for DAMAGE/DOT,
// but add for ALL_EFFECTS/EFFECT1/EFFECT2/EFFECT3. Flat adds after scaling.
// Keep float intermediates, matching source ApplyEffectModifiers, and truncate
// only when a concrete local integer amount is produced.
inline float localSpellAmountModifier(const LocalRealmPlayer& p,const LocalWorldContent& c,
                                      const LocalSpellDefinition& cast,float base,uint8_t operation) {
    base=std::clamp(base,0.f,1000000.f);
    if(p.dead || p.classId<1 || p.classId>11 || !cast.spellFamily || !validLocalTalents(p))return base;
    if(operation!=0&&operation!=3&&operation!=8&&operation!=12&&operation!=22&&operation!=23)return base;
    float multiplier=1.f;
    int64_t flat=0;
    const auto one=[&](const LocalPassiveCastModifier& mod) {
        do {
            // 2.89: a percentage DAMAGE/DOT reduction multiplies too (never below zero).
            const bool multiplicativeReduction=mod.percentage&&(operation==0||operation==22)&&mod.amount<0&&mod.amount>=-100;
            if(!mod.active || mod.operation!=operation || (mod.amount<=0&&!multiplicativeReduction))continue;
            bool match=false;
            for(unsigned k=0;k<3;++k)match=match || (mod.mask[k]&cast.spellFamilyFlags[k]);
            if(!match)continue;
            if(!mod.percentage)flat+=mod.amount;
            else if(base!=0.f) {
                if(operation==0||operation==22)multiplier*=float(100+int64_t(mod.amount))/100.f;
                else multiplier+=float(mod.amount)/100.f;
            }
        } while(false);
    };
    const auto apply=[&](const LocalSpellDefinition& source){for(const auto& mod:source.passiveCastModifiers)one(mod);};
    // a worn enchantment's equip spell modifiers (a warlock's Firestone).
    forEachLocalItemEnchantSpellMod(p,cast.spellFamily,one);
    for(auto [id,rank]:p.talents) {
        const auto* talent=localTalentSpell(c,id,rank);
        if(!talent || !talent->passive || !talent->unsupportedReason.empty() ||
           !(talent->allowableClasses&(1u<<(p.classId-1))) || talent->spellFamily!=cast.spellFamily ||
           !localTalentPrerequisitesReady(p,c,*talent))continue;
        apply(*talent);
    }
    // 2.89: the active group's glyph auras (Player::ApplySpellMod walks every
    // spell modifier the character owns, glyph auras included).
    forEachLocalGlyphPassive(p,c,[&](const LocalSpellDefinition& glyph){if(glyph.spellFamily==cast.spellFamily)apply(glyph);});
    // a timed aura's spell modifiers while the character holds it (Divine
    // Plea's ADD_PCT_MODIFIER SPELLMOD_DAMAGE on the paladin's heals).
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* buff=c.spell(a.spellId);buff&&buff->buffTimedSpellMods&&buff->unsupportedReason.empty()&&buff->spellFamily==cast.spellFamily)apply(*buff);
    return std::clamp(base*multiplier+float(flat),0.f,1000000.f);
}
// DBC points-per-combo enter before effect modifiers (SpellEffectInfo::CalcValue).
// Weapon and class-specific AP bonuses follow, then the DAMAGE/DOT stage. Slot 255 denotes absent or combined effects, never EFFECT1 by default.
// Generic source admission keeps slot-specific talents away from aggregates.
inline uint32_t localSpellEffectAmountAfterTalents(const LocalRealmPlayer& p,const LocalWorldContent& c,
                                                  const LocalSpellDefinition& d,uint32_t base,bool periodic,uint8_t comboPoints=0) {
    const float sourceAmount=std::clamp(float(base)+(periodic?d.periodicPerCombo:d.directPerCombo)*std::min(uint8_t(5),comboPoints),0.f,1000000.f);
    const auto slot=periodic?d.periodicEffectSlot:d.directEffectSlot;
    if(slot>2)return uint32_t(sourceAmount);
    const auto all=localSpellAmountModifier(p,c,d,sourceAmount,8);
    constexpr uint8_t operations[]={3,12,23};
    return uint32_t(localSpellAmountModifier(p,c,d,all,operations[slot]));
}
// Unit::ApplyEffectModifiers on a float value: ALL_EFFECTS, then the
// effect slot's own EFFECT1/2/3 (3.57 spell_warr_rend's weapon bonus).
inline float localSpellEffectModifiers(const LocalRealmPlayer& p,const LocalWorldContent& c,
                                       const LocalSpellDefinition& d,float value,uint8_t slot) {
    const auto all=localSpellAmountModifier(p,c,d,value,8);
    constexpr uint8_t operations[]={3,12,23};
    return slot>2?all:localSpellAmountModifier(p,c,d,all,operations[slot]);
}
// Direct damage/healing uses operation 0; periodic damage/healing uses 22.
// Periodic callers snapshot this per-stack amount when the aura is applied.
inline uint32_t localSpellAmountAfterTalents(const LocalRealmPlayer& p,const LocalWorldContent& c,
                                            const LocalSpellDefinition& d,uint32_t base,bool periodic) {
    return uint32_t(localSpellAmountModifier(p,c,d,float(base),periodic?22:0));
}
}
