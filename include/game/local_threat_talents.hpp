#pragma once
#include "game/local_talents.hpp"
#include "game/local_spell_equipment.hpp"
#include "game/local_spell_threat.hpp"
#include "game/local_item_enchant.hpp"
namespace wowee::game {
// ThreatManager::CalculateModifiedThreat (ThreatManager.cpp:708-762): the
// spell_threat.pctMod , the op-2 SPELLMOD_THREAT, then the aura-10
// school multipliers, which this build carries as the form's threatPercent and
// the negative-only passive school talents.
// the MOD_THREAT of the active form's linked aura (kLocalFormLinkedAuras):
// 143 in Defensive Stance and in the bear forms, 100 otherwise.
inline uint32_t localFormLinkedThreatPct(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    const auto* f=localActiveForm(p);if(!f)return 100;
    for(const auto& link:kLocalFormLinkedAuras)if(link.forms&(uint64_t(1)<<(f->form-1)))
        if(const auto* child=c.spell(link.child);child&&child->unsupportedReason.empty()&&child->formLinkedThreatPct)return child->formLinkedThreatPct;
    return 100;
}
inline uint64_t localTalentThreat(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition* spell,uint64_t amount) {
    amount=localSpellThreatPct(spell,amount);
    if(const auto* f=localActiveForm(p)) {
        // SPELLMOD_EFFECT3 of a Stances-bound talent on the stance passive's MOD_THREAT (Improved Berserker Stance).
        int32_t formThreat=f->threatPercent;
        if(p.classId>=1&&p.classId<=11&&validLocalTalents(p)&&f->form>=1&&f->form<=32)for(auto [id,rank]:p.talents)
            if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&s->passiveFormThreatFlat&&
               (s->passiveRequiredForms&(1u<<(f->form-1)))&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s))
                formThreat+=s->passiveFormThreatFlat;
        amount=amount*uint32_t(std::max(formThreat,0))/100*localFormLinkedThreatPct(p,c)/100;
    }
    if(p.classId>=1&&p.classId<=11)for(auto [id,rank]:p.talents) {
        const auto* talent=localTalentSpell(c,id,rank);
        if(!talent||!talent->passive||!talent->unsupportedReason.empty()||!(talent->allowableClasses&(1u<<(p.classId-1)))||
           !(talent->passiveSchoolThreatMask&(spell?spell->schoolMask:1u))||talent->passiveSchoolThreatPercent>=0||talent->passiveSchoolThreatPercent< -100||
           !localTalentPrerequisitesReady(p,c,*talent)||!localSpellEquipmentReady(p,c,*talent))continue;
        amount=amount*uint32_t(100+talent->passiveSchoolThreatPercent)/100;
    }
    // MOD_THREAT of a timed self buff on the spell's school (Righteous Fury: holy).
    for(const auto& aura:p.statAuras) {
        const auto* buff=c.spell(aura.spellId);
        if(!aura.remainingMs||!buff||!buff->buffThreatPct||!(buff->buffThreatSchoolMask&(spell?spell->schoolMask:1u)))continue;
        amount=amount*uint32_t(100+buff->buffThreatPct)/100;
    }
    // and a worn enchantment's (a cloak's or glove's subtlety or threat).
    forEachLocalItemEnchantAmount(p,110,spell?spell->schoolMask:1u,[&](int32_t pct){amount=amount*uint32_t(100+pct)/100;});
    return spell?amount*uint32_t(100+localTalentCastModifier(p,c,*spell,2,true))/100:amount;
}
}
