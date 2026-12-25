#pragma once
#include "game/local_quest_extra_rewards.hpp"
#include "game/local_forms.hpp"
#include <algorithm>
#include <initializer_list>
#include "game/local_arcane.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_area_aura.hpp" // 4.320 health-state passives
#include "game/local_school_power_cost.hpp"
#include "game/local_class_pools.hpp"
#include "game/local_runeforging.hpp"
#include "game/local_item_enchant.hpp" // 4.146
#include "game/local_spell_critical.hpp" // 4.180
#include "game/local_spell_equipment.hpp" // 4.512 Player::ApplyItemDependentAuras
namespace wowee::game {
float localMeleeSpeed(const LocalRealmPlayer&,const LocalWorldContent&,bool offHand);
inline unsigned localTalentPointsSpent(const LocalRealmPlayer& p){unsigned n=0;for(auto [id,rank]:p.talents)n+=rank;return n;}
/// 4.1050 Player::CalculateTalentsPoints: a level's point from 10 on; a death knight in the Scarlet Enclave (map 609)
/// has those from 56 on plus the quests' RewardTalents (m_questRewardTalentCount), at most the level's.
inline unsigned localTalentPointsEarned(const LocalRealmPlayer& p){
    const unsigned base=p.level>9?p.level-9:0;
    if(p.classId!=6||p.mapId!=609)return base;
    unsigned points=p.level<56?0:p.level-55;
    for(const auto quest:p.completedQuestIds)if(const auto* r=localQuestExtraReward(quest))points+=r->talents;
    return std::min(points,base);
}
inline unsigned localTalentPointsAvailable(const LocalRealmPlayer& p){const unsigned earned=localTalentPointsEarned(p),spent=localTalentPointsSpent(p);return earned>spent?earned-spent:0;}
inline const LocalSpellDefinition* localTalentSpell(const LocalWorldContent& c,uint32_t id,uint8_t rank){
    if(c.talentIndexReady) {
        const std::array<uint32_t,3> key{id,rank,0};
        const auto found=std::lower_bound(c.talentSpellIndex.begin(),c.talentSpellIndex.end(),key);
        return found!=c.talentSpellIndex.end() && (*found)[0]==id && (*found)[1]==rank?c.spell((*found)[2]):nullptr;
    }
    for(const auto& s:c.spells)if(s.talentId==id && s.talentRank==rank)return &s;return nullptr;
}
inline bool validLocalTalentAllocation(const std::vector<std::pair<uint32_t,uint8_t>>& talents,uint8_t level){
    unsigned spent=0;for(auto [id,rank]:talents)spent+=rank;
    if(talents.size()>71 || spent>unsigned(level>9?level-9:0))return false;
    uint32_t previous=0;for(auto [id,rank]:talents){if(!id || id<=previous || !rank || rank>5)return false;previous=id;}return true;
}
inline bool validLocalTalents(const LocalRealmPlayer& p){return validLocalTalentAllocation(p.talents,p.level);}
// 2.89: a glyph passive is live while its glyph sits in a socket of the active
// talent group (Player::ActivateSpec casts the new group's glyph auras). The
// talent gates - class tab, prerequisites - do not apply to a glyph; its class
// is the glyph item's own and is checked at the socket and again here.
template<class F> inline void forEachLocalGlyphPassive(const LocalRealmPlayer& p,const LocalWorldContent& c,F&& f){
    if(p.classId<1 || p.classId>11)return;
    for(const auto id:p.glyphs)if(id)if(const auto* g=c.glyph(id))if(const auto* s=c.spell(g->spellId))
        if(s->glyphId==id && s->passive && s->unsupportedReason.empty() && (s->allowableClasses&(1u<<(p.classId-1))))f(*s);
}
// the amount of the caster's glyph OVERRIDE_CLASS_SCRIPTS of this
// MiscValue whose class mask affects the spell (AuraEffect::IsAffectedOnSpell).
inline int32_t localGlyphOverrideScript(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& spell,uint32_t misc){
    int32_t amount=0;
    forEachLocalGlyphPassive(p,c,[&](const LocalSpellDefinition& g){
        if(amount||g.overrideScript!=misc||g.spellFamily!=spell.spellFamily)return;
        for(unsigned k=0;k<3;++k)if(g.overrideScriptMask[k]&spell.spellFamilyFlags[k]){amount=g.glyphDummyAmount;return;}
    });
    return amount;
}
// Unit::HasAura of a glyph's aura for a spell script (spell_mage_blast_wave):
// its glyph sits in a socket of the active talent group.
inline bool localGlyphAuraActive(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t auraSpell){
    for(const auto id:p.glyphs)if(id)if(const auto* g=c.glyph(id);g&&g->spellId==auraSpell)return true;
    return false;
}
// Keep saved allocations, but never execute an effect whose direct required
// talent is missing, belongs to another class or has no supported definition.
// This deliberately does not rebuild historical tier/point progression.
inline bool localTalentPrerequisitesReady(const LocalRealmPlayer& p,const LocalWorldContent& c,
                                         const LocalSpellDefinition& talent) {
    if(p.classId<1||p.classId>11)return false;
    for(size_t i=0;i<talent.talentPrerequisites.size();++i)if(const auto required=talent.talentPrerequisites[i]) {
        const auto allocated=std::find_if(p.talents.begin(),p.talents.end(),
            [&](const auto& entry){return entry.first==required;});
        if(allocated==p.talents.end()||allocated->second<unsigned(talent.talentPrerequisiteRanks[i])+1)return false;
        const auto* definition=localTalentSpell(c,required,allocated->second);
        if(!definition||!definition->unsupportedReason.empty()||
           !(definition->allowableClasses&(1u<<(p.classId-1))))return false;
    }
    return true;
}
// Aura 52 is applied to the weapon used by this attack. An allocation stores
// only its current rank; resetting or replacing it therefore needs no cache.
// Callers must establish that the weapon is owned and valid in its hand slot.
// UINT32_MAX denotes an unarmed/form attack: only unrestricted auras match it.
inline uint32_t localTalentWeaponCritPct(const LocalRealmPlayer& p,const LocalWorldContent& c,
                                       uint32_t itemClass,uint32_t subclass,uint32_t inventoryType) {
    if(p.dead || p.classId<1 || p.classId>11 || !validLocalTalents(p))return 0;
    uint32_t percent=0;
    for(auto [id,rank]:p.talents) {
        const auto* s=localTalentSpell(c,id,rank);
        if(!s || !s->passive || !s->unsupportedReason.empty() || !s->passiveMeleeCritPct ||
           !(s->allowableClasses&(1u<<(p.classId-1))) || !localTalentPrerequisitesReady(p,c,*s))continue;
        if(s->requiredItemClass>=0 && uint32_t(s->requiredItemClass)!=itemClass)continue;
        if(s->requiredItemSubclasses && (subclass>=32 || !(s->requiredItemSubclasses&(1u<<subclass))))continue;
        if(s->requiredInventoryTypes && (inventoryType>=32 || !(s->requiredInventoryTypes&(1u<<inventoryType))))continue;
        percent=std::min(100u,percent+uint32_t(s->passiveMeleeCritPct));
    }
    // a proc child's timed aura 52 with EquippedItemClass -1 (Master Tactician).
    for(const auto& a:p.statAuras) {
        if(!a.remainingMs||a.mapId!=p.mapId||a.instanceId!=p.instanceId)continue;
        const auto* s=c.spell(a.spellId);
        if(s&&!s->passive&&s->procParentTalentId&&s->passiveMeleeCritPct&&s->requiredItemClass<0&&s->unsupportedReason.empty())
            percent=std::min(100u,percent+uint32_t(s->passiveMeleeCritPct));
    }
    return percent;
}
// Total-stat modifiers apply after racial/base and equipped attributes. Base
// attributes stay available separately for UI and diminishing-return formulas.
/// The aura-137 multiplier the allocated talents contribute, separately from the
/// truncation, so a caller that has another aura-137 source (a form boost, since
/// the implementation) can multiply both and truncate ONCE - which is what the reference does,
/// since GetTotalAuraMultiplierByMiscValue sums every aura before the one
/// UNIT_FIELD_STAT write.
inline float localTalentTotalStatMultiplier(const LocalRealmPlayer& p,const LocalWorldContent& c,size_t stat) {
    if(stat>=5 || p.dead || p.classId<1 || p.classId>11)return 1.f;
    // a worn rune's MOD_TOTAL_STAT_PERCENTAGE of stamina (Stoneskin
    // Gargoyle, Nerubian Carapace) beside the talents'.
    float multiplier=stat==2?localRuneEquipTotals(p,c).staminaMultiplier:1.f;
    // a worn meta gem's MOD_TOTAL_STAT_PERCENTAGE (type 137, the stat's bit).
    forEachLocalItemEnchantAmount(p,137,1u<<stat,[&](int32_t amount){multiplier*=1.f+float(amount)/100.f;});
    if(!validLocalTalents(p))return multiplier;
    for(auto [id,rank]:p.talents) {
        const auto* s=localTalentSpell(c,id,rank);
        if(!s || !s->passive || !s->unsupportedReason.empty() || !s->passiveTotalStatPct[stat] ||
           !(s->allowableClasses&(1u<<(p.classId-1))) || !localTalentPrerequisitesReady(p,c,*s))continue;
        // a Stances-bound rank only in its form (Improved Berserker Stance).
        if(s->passiveRequiredForms){const auto* f=localActiveForm(p);if(!f||f->form<1||f->form>32||!(s->passiveRequiredForms&(1u<<(f->form-1))))continue;}
        multiplier*=1+float(s->passiveTotalStatPct[stat])/100;
    }
    // AuraEffect::HandleAuraModShapeshift's Heart of the Wild: in Bear or Dire Bear
    // Form 24899 (MOD_TOTAL_STAT_PERCENTAGE of stamina) at half the talent's intellect value.
    if(stat==2)if(const auto* f=localActiveForm(p);f&&(f->form==5||f->form==8))
        for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
            s->passiveWildFormPct&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s)){multiplier*=1+float(s->passiveWildFormPct)/100;break;}
    return multiplier;
}
/// 4.642 Master Shapeshifter's amount while the druid is in the given form (HandleShapeshiftBoosts casts the
/// form's 48418 / 48420 / 48421 / 48422 with it), else 0.
inline int32_t localMasterShapeshifterPct(const LocalRealmPlayer& p,const LocalWorldContent& c,std::initializer_list<uint32_t> forms) {
    if(p.dead||p.classId!=11||!validLocalTalents(p))return 0;
    const auto* f=localActiveForm(p);
    if(!f||std::find(forms.begin(),forms.end(),uint32_t(f->form))==forms.end())return 0;
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
        s->passiveMasterShapeshifterPct&&(s->allowableClasses&1024u)&&localTalentPrerequisitesReady(p,c,*s))return s->passiveMasterShapeshifterPct;
    return 0;
}
/// 4.627 the learned talents' SPELL_AURA_MOD_RAGE_FROM_DAMAGE_DEALT (Endless Rage), summed.
inline int32_t localTalentRageFromDamagePct(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(p.dead || p.classId<1 || p.classId>11 || !validLocalTalents(p))return 0;
    int32_t total=0;
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&s->passiveRageFromDamagePct&&
        (s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s))total+=s->passiveRageFromDamagePct;
    return total;
}
inline int32_t localTalentTotalStat(const LocalRealmPlayer& p,const LocalWorldContent& c,size_t stat,int32_t value) {
    // Keep the source's float multiplier followed by integer truncation,
    // including its boundary behavior (50 * 1.06f becomes 52, not 53).
    return int32_t(std::clamp(float(value)*localTalentTotalStatMultiplier(p,c,stat),0.f,1000000.f));
}
/// 4.471 the learned talents' MOD_DAMAGE_PERCENT_TAKEN on the hit's schools
/// (GetTotalAuraMultiplierByMiscMask), as the percentage to add.
inline int32_t localTalentSchoolTakenPct(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t schoolMask) {
    if(p.dead)return 0;
    float factor=1.f;
    // a worn meta gem's MOD_DAMAGE_PERCENT_TAKEN (type 87, the school mask).
    forEachLocalItemEnchantAmount(p,87,schoolMask,[&](int32_t amount){factor*=1.f+float(amount)/100.f;});
    if(p.classId<1 || p.classId>11 || !validLocalTalents(p))return int32_t(std::lround((factor-1.f)*100.f));
    for(auto [id,rank]:p.talents) {
        const auto* s=localTalentSpell(c,id,rank);
        if(!s || !s->passive || !s->unsupportedReason.empty() || !s->passiveSchoolTakenPct || !(s->passiveSchoolTakenMask&schoolMask) ||
           !(s->allowableClasses&(1u<<(p.classId-1))) || !localTalentPrerequisitesReady(p,c,*s))continue;
        // a Stances-bound rank only in its form (Improved Defensive Stance).
        if(s->passiveRequiredForms){const auto* f=localActiveForm(p);if(!f||f->form<1||f->form>32||!(s->passiveRequiredForms&(1u<<(f->form-1))))continue;}
        factor*=1.f+float(s->passiveSchoolTakenPct)/100.f;
    }
    // spell_dru_primal_tenacity's SCHOOL_ABSORB: in Cat Form while stunned (a STUN control on the character)
    // the share of every school's damage the talent names is absorbed.
    if(const auto* f=localActiveForm(p);f&&f->form==1&&
       std::any_of(p.harmfulAuras.begin(),p.harmfulAuras.end(),[](const auto& a){return (localControlKindMask(a.controlKind)&1)!=0;}))
        for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
            s->passiveStunnedCatAbsorbPct&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s)){factor*=1.f-float(s->passiveStunnedCatAbsorbPct)/100.f;break;}
    // spell_rog_nerves_of_steel: the same absorb while fleeing or stunned (a FEAR or STUN control).
    if(std::any_of(p.harmfulAuras.begin(),p.harmfulAuras.end(),[](const auto& a){return (localControlKindMask(a.controlKind)&5)!=0;}))
        for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
            s->passiveStunFearAbsorbPct&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s)){factor*=1.f-float(s->passiveStunFearAbsorbPct)/100.f;break;}
    return int32_t(std::lround((factor-1.f)*100.f));
}
// Player::UpdateSpellCritChance's MOD_SPELL_CRIT_CHANCE_SCHOOL by misc mask: the talents' sum for one school.
inline uint32_t localTalentSchoolSpellCritPct(const LocalRealmPlayer& p,const LocalWorldContent& c,unsigned school) {
    if(p.dead || p.classId<1 || p.classId>11 || school>6)return 0;
    uint32_t total=0;
    // and a timed aura's MOD_SPELL_CRIT_CHANCE_SCHOOL (Master Demonologist on the warlock).
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* s=c.spell(a.spellId);s&&s->unsupportedReason.empty()&&s->buffSchoolCritPct>0&&(s->buffSchoolCritMask&(1u<<school)))
            total+=uint32_t(s->buffSchoolCritPct);
    if(!validLocalTalents(p))return total;
    for(auto [id,rank]:p.talents)
        if(const auto* s=localTalentSpell(c,id,rank);s && s->passive && s->unsupportedReason.empty() && s->passiveSchoolCritPct &&
           (s->passiveSchoolCritMask&(1u<<school)) && (s->allowableClasses&(1u<<(p.classId-1))) && localTalentPrerequisitesReady(p,c,*s))
            total+=s->passiveSchoolCritPct;
    return total;
}
inline uint32_t localTalentSpellCritPct(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(p.dead || p.classId<1 || p.classId>11 || !validLocalTalents(p))return 0;
    uint32_t percent=0;
    for(auto [id,rank]:p.talents) {
        const auto* s=localTalentSpell(c,id,rank);
        if(!s || !s->passive || !s->unsupportedReason.empty() || !s->passiveSpellCritPct ||
           !(s->allowableClasses&(1u<<(p.classId-1))) || !localTalentPrerequisitesReady(p,c,*s) ||
           !localSpellEquipmentReady(p,c,*s))continue; // 4.512 a weapon-bound rank only with a fitting weapon (Dark Conviction)
        percent=std::min(100u,percent+uint32_t(s->passiveSpellCritPct));
    }
    return percent;
}
inline uint32_t localTalentBonus(const LocalRealmPlayer& p,const LocalWorldContent& c,bool armor){
    uint64_t value=0;for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s && s->unsupportedReason.empty())value+=armor?s->passiveArmor:s->passiveHealth;
    return uint32_t(std::min(uint64_t(100000),value));
}
// Only the learned rank contributes. Family identity AND intersection with
// any of the three mask words are required; matching bit numbers in another
// class family cannot grant protection. Modifier 9 percentages add, capped at 100.
inline uint32_t localTalentPushbackReduction(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& cast) {
    if(p.dead || p.classId<1 || p.classId>11 || !cast.spellFamily)return 0;
    uint32_t percent=0;
    for(auto [id,rank]:p.talents) {
        const auto* s=localTalentSpell(c,id,rank);
        if(!s || !s->passive || !s->unsupportedReason.empty() || !s->passivePushbackPct ||
           !(s->allowableClasses&(1u<<(p.classId-1))) || s->spellFamily!=cast.spellFamily)continue;
        bool matches=false;
        for(unsigned k=0;k<3;++k)matches=matches || (s->pushbackSpellMask[k]&cast.spellFamilyFlags[k]);
        if(matches)percent=std::min(100u,percent+uint32_t(s->passivePushbackPct));
    }
    // a talent's REDUCE_PUSHBACK on every spell (GetTotalAuraModifier), only in its Stances form (Improved Shadowform).
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&s->passiveAuraPushbackPct&&
        (s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s)) {
        if(s->passiveRequiredForms){const auto* f=localActiveForm(p);if(!f||f->form<1||f->form>32||!(s->passiveRequiredForms&(1u<<(f->form-1))))continue;}
        percent=std::min(100u,percent+uint32_t(s->passiveAuraPushbackPct));
    }
    forEachLocalGlyphPassive(p,c,[&](const LocalSpellDefinition& s){
        if(!s.passivePushbackPct || s.spellFamily!=cast.spellFamily)return;
        bool matches=false;
        for(unsigned k=0;k<3;++k)matches=matches || (s.pushbackSpellMask[k]&cast.spellFamilyFlags[k]);
        if(matches)percent=std::min(100u,percent+uint32_t(s.passivePushbackPct));
    });
    // a timed aura's SPELLMOD_NOT_LOSE_CASTING_TIME (Icy Veins) while it holds.
    for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
        if(const auto* s=c.spell(aura.spellId);s&&s->buffTimedSpellMods&&s->unsupportedReason.empty()&&s->spellFamily==cast.spellFamily)
            for(const auto& mod:s->passiveCastModifiers)if(mod.active&&mod.operation==9&&mod.percentage&&mod.amount>0) {
                bool matches=false;
                for(unsigned k=0;k<3;++k)matches=matches || (mod.mask[k]&cast.spellFamilyFlags[k]);
                if(matches)percent=std::min(100u,percent+uint32_t(mod.amount));
            }
    return percent;
}
// Unit::ModSpellDuration (a harmful spell): per mechanic of the mask the target's total
// MECHANIC_DURATION_MOD - known passives, learned talent ranks and timed auras (Martyrdom's
// Focused Casting) - and the strongest (lowest) of those totals.
inline int32_t localMechanicDurationMod(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t mechanics) {
    std::array<int32_t,32> total{};
    const auto add=[&](const LocalSpellDefinition& s){for(const auto& [m,pct]:s.passiveMechanicDuration)if(m&&m<32&&(mechanics&(1u<<m)))total[m]+=pct;};
    for(const auto id:p.knownSpells)if(const auto* s=c.spell(id);s&&s->passive&&!s->talentId&&s->unsupportedReason.empty())add(*s);
    if(p.classId>=1&&p.classId<=11&&validLocalTalents(p))
        for(auto [tid,rank]:p.talents)if(const auto* s=localTalentSpell(c,tid,rank);s&&s->passive&&s->unsupportedReason.empty()&&
            (s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s))add(*s);
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* s=c.spell(a.spellId);s&&!s->passive&&s->triggeredOnly&&s->unsupportedReason.empty()) {
            add(*s);
            // Improved Concentration Aura's 63510: MECHANIC_DURATION_MOD of interrupt (26) and silence (9).
            if(a.spellId==63510&&a.hasProcAmountSnapshot)for(const uint32_t m:{26u,9u})if(mechanics&(1u<<m))total[m]-=int32_t(std::min<uint32_t>(a.procAmountSnapshot,100));
        }
    // a worn meta gem's MECHANIC_DURATION_MOD (type 232, the mechanic's bit as arg).
    for(uint32_t m=1;m<32;++m)if(mechanics&(1u<<m))forEachLocalItemEnchantAmount(p,232,1u<<m,[&](int32_t amount){total[m]+=amount;});
    int32_t mod=0;for(const auto v:total)mod=std::min(mod,v);
    return std::max(-100,mod);
}
// Unconditional positive amount/range and negative cast/cost/recovery modifiers.
// Only the current learned rank contributes; reset needs no cache flush.
inline int32_t localTalentCastModifier(const LocalRealmPlayer& p,const LocalWorldContent& c,
                                      const LocalSpellDefinition& cast,uint8_t operation,bool percentage=false) {
    if(p.dead || p.classId<1 || p.classId>11 || !cast.spellFamily || !validLocalTalents(p))return 0;
    int64_t amount=0;
    const auto addOne=[&](const LocalPassiveCastModifier& mod) {
        if(mod.anyDirection) {
            if(!mod.active||mod.operation!=operation||mod.percentage!=percentage)return;
            bool match=false;
            for(unsigned k=0;k<3;++k)match=match || (mod.mask[k]&cast.spellFamilyFlags[k]);
            if(match)amount+=mod.amount;
            return;
        }
        if(mod.active && mod.operation==operation && mod.percentage==percentage &&
            // Op 16 (SPELLMOD_RESIST_MISS_CHANCE, Object.cpp:3585-3586) raises the
            // caster's hit chance, so its beneficial direction is positive like
            // the others listed here. 0 accepted producers (audit D12).
            // 2.89: DURATION and COOLDOWN are applied in both directions.
            ((operation==1||operation==11)?mod.amount!=0:
             // 4.179/4.180 CHARGES, RADIUS, CRIT_DAMAGE_BONUS and JUMP_TARGETS raise.
            (operation==0||operation==3||operation==4||operation==5||operation==6||operation==7||operation==8||operation==12||operation==15||operation==16||operation==17||operation==22||operation==23||operation==24)?mod.amount>0:mod.amount<0)) {
            bool match=false;
            for(unsigned k=0;k<3;++k)match=match || (mod.mask[k]&cast.spellFamilyFlags[k]);
            if(match)amount+=mod.amount;
        }
    };
    const auto add=[&](const LocalSpellDefinition& s){for(const auto& mod:s.passiveCastModifiers)addOne(mod);};
    // a worn enchantment's equip spell modifiers (a warlock's Firestone).
    forEachLocalItemEnchantSpellMod(p,cast.spellFamily,addOne);
    // the shapeshift form's boost modifiers (Shadowform's 49868 CRIT_DAMAGE_BONUS).
    if(p.formSpellId)if(const auto* form=c.spell(p.formSpellId);form&&form->formId&&form->unsupportedReason.empty()&&form->spellFamily==cast.spellFamily)add(*form);
    // an active ADD_FLAT/PCT_MODIFIER aura (Unholy Presence) uses the
    // same Player::GetTotalSpellMod bucket as passive talents and glyphs, but
    // only while that exact aura application is alive on this map/instance.
    for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
        if(const auto* s=c.spell(aura.spellId);s&&s->buffTimedSpellMods&&!s->passive&&s->unsupportedReason.empty()&&s->spellFamily==cast.spellFamily)
            for(uint8_t k=0;k<std::max<uint8_t>(1,aura.stacks);++k)add(*s); // 4.290 AuraEffect amount x stacks (Combustion's 28682)
    // an active seal's zero SPELLMOD_COST percentage on the spells it names, its amount the
    // paladin's own EFFECT2 modifier of the seal (Glyph of Seal of Wisdom: healing spells -5 %).
    if(operation==14&&percentage)
        for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
            if(const auto* s=c.spell(aura.spellId);s&&s->sealProfile&&s->unsupportedReason.empty()&&s->spellFamily==cast.spellFamily) {
                bool match=false;
                for(unsigned k=0;k<3;++k)match=match||(s->sealCostMask[k]&cast.spellFamilyFlags[k]);
                if(match)amount+=localTalentCastModifier(p,c,*s,12,false);
            }
    // likewise an active seal's zero DAMAGE percentage (Seal of Light), its amount the paladin's
    // EFFECT2 modifier of the seal (Glyph of Seal of Light: +5 % on her heals).
    if(operation==0&&percentage)
        for(const auto& aura:p.statAuras)if(aura.remainingMs&&aura.mapId==p.mapId&&aura.instanceId==p.instanceId)
            if(const auto* s=c.spell(aura.spellId);s&&s->sealProfile&&s->unsupportedReason.empty()&&s->spellFamily==cast.spellFamily) {
                bool match=false;
                for(unsigned k=0;k<3;++k)match=match||(s->sealHealMask[k]&cast.spellFamilyFlags[k]);
                if(match)amount+=localTalentCastModifier(p,c,*s,12,false);
            }
    for(auto [id,rank]:p.talents) {
        const auto* s=localTalentSpell(c,id,rank);
        if(!s || !s->passive || !s->unsupportedReason.empty() ||
           !(s->allowableClasses&(1u<<(p.classId-1))) || s->spellFamily!=cast.spellFamily || !localTalentPrerequisitesReady(p,c,*s))continue;
        add(*s);
    }
    // a talent's learned passive of a health state (Fiery Payback's 44440):
    // its modifiers while the state holds.
    for(const auto id:p.knownSpells)if(const auto* s=c.spell(id);s&&s->learnedByTalentId&&localHealthStatePassive(*s)&&s->spellFamily==cast.spellFamily&&localHealthStateReady(p,*s))add(*s);
    // a talent's learned passive spell modifier (Tree of Life Passive's 5420, Stances 0).
    for(const auto id:p.knownSpells)if(const auto* s=c.spell(id);s&&s->learnedByTalentId&&s->learnedPassiveMods&&s->unsupportedReason.empty()&&s->spellFamily==cast.spellFamily)add(*s);
    // 2.89: the glyphs of the active group are SPELL_AURA_ADD_FLAT/PCT_MODIFIER
    // auras on the character like a talent's, summed by the same
    // Player::GetTotalSpellMod.
    forEachLocalGlyphPassive(p,c,[&](const LocalSpellDefinition& s){if(s.spellFamily==cast.spellFamily)add(s);});
    if(operation==0||operation==3||operation==8||operation==12||operation==22||operation==23)
        return int32_t(std::clamp(amount,int64_t(0),percentage?int64_t(1000):int64_t(1000000)));
    // a timed CRITICAL_CHANCE percentage may forbid the crit (Surge of Light's -10000 %).
    if(operation==7&&percentage)return int32_t(std::clamp(amount,int64_t(-100),int64_t(1000)));
    if(operation==4||operation==5||operation==6||operation==7||operation==15||operation==16||operation==17)
        return int32_t(std::clamp(amount,int64_t(0),percentage?int64_t(1000):int64_t(100)));
    if(operation==1)
        return int32_t(std::clamp(amount,percentage?int64_t(-100):int64_t(-600000),percentage?int64_t(1000):int64_t(600000)));
    if(operation==11)
        return int32_t(std::clamp(amount,percentage?int64_t(-100):int64_t(-3600000),percentage?int64_t(1000):int64_t(3600000)));
    return int32_t(std::clamp(amount,percentage?int64_t(-100):operation==11?int64_t(-3600000):int64_t(-60000),int64_t(0)));
}
// Unit::SpellCriticalDamageBonus: the crit bonus (the part above the
// base amount) goes through SPELLMOD_CRIT_DAMAGE_BONUS (Glyphs of Flame Shock,
// Searing Pain, Arcane Missiles) before the base is added back.
inline int32_t localTalentCritDamageBonusPct(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t schoolMask);
inline uint32_t localCasterCriticalAmount(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& d,uint32_t amount) {
    uint32_t crit=localMagicCriticalAmount(amount);
    // GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_CRIT_DAMAGE_BONUS, school): AddPct on damage + damage / 2.
    if(const int32_t mod=localTalentCritDamageBonusPct(p,c,d.schoolMask?d.schoolMask:1u))
        crit=uint32_t(std::clamp<int64_t>(int64_t(crit)+int64_t(crit)*mod/100,0,1000000));
    const int32_t pct=localTalentCastModifier(p,c,d,15,true);
    const int32_t flat=localTalentCastModifier(p,c,d,15,false);
    if(!pct&&!flat)return crit;
    const float bonus=(float(int32_t(crit-amount))+float(flat))*(100.f+float(pct))/100.f;
    return uint32_t(std::clamp<int64_t>(int64_t(amount)+int64_t(bonus),0,1000000));
}
// Unit::SpellCriticalHealingBonus: the heal plus half, then x GetTotalAuraMultiplier(SPELL_AURA_MOD_CRITICAL_HEALING_AMOUNT)
// of the healer's learned ranks (Touched by the Light), truncated.
inline uint32_t localHealCriticalAmount(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t amount) {
    const uint32_t crit=localMagicCriticalAmount(amount);
    if(p.dead)return crit;
    float multiplier=1.f;
    // a worn meta gem's MOD_CRITICAL_HEALING_AMOUNT (Revitalizing Skyflare: 3 %).
    forEachLocalItemEnchantAmount(p,50,0u,[&](int32_t pct){multiplier*=1.f+float(pct)/100.f;});
    if(p.classId<1||p.classId>11||!validLocalTalents(p))return multiplier==1.f?crit:uint32_t(std::clamp(float(crit)*multiplier,0.f,1000000.f));
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
        s->passiveCritHealAmountPct&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s))multiplier*=1.f+float(s->passiveCritHealAmountPct)/100.f;
    return multiplier==1.f?crit:uint32_t(std::clamp(float(crit)*multiplier,0.f,1000000.f));
}
// Unit::isBlockCritical: GetTotalAuraModifier(SPELL_AURA_MOD_BLOCK_CRIT_CHANCE) of the learned ranks.
inline int32_t localTalentBlockCritPct(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(p.dead || p.classId<1 || p.classId>11 || !validLocalTalents(p))return 0;
    int32_t percent=0;
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
        s->passiveBlockCritPct&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s))percent+=s->passiveBlockCritPct;
    return std::min(percent,100);
}
// Prey on the Weak's 58670 amount (the learned rank's EFFECT_0).
inline int32_t localTalentPreyCritDamagePct(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(p.dead || p.classId<1 || p.classId>11 || !validLocalTalents(p))return 0;
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
        s->passivePreyCritDamagePct&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s))return s->passivePreyCritDamagePct;
    return 0;
}
// GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_CRIT_DAMAGE_BONUS, school) of the learned
// talent ranks, each only while its weapon requirement is met (Poleaxe Specialization).
inline int32_t localTalentCritDamageBonusPct(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t schoolMask) {
    if(p.dead)return 0;
    int32_t percent=0;
    // a worn meta gem's MOD_CRIT_DAMAGE_BONUS (Relentless / Chaotic: 3 %, every school).
    forEachLocalItemEnchantAmount(p,163,schoolMask,[&](int32_t amount){percent+=amount;});
    if(p.classId<1 || p.classId>11 || !validLocalTalents(p))return percent;
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
        s->passiveCritDamagePct&&(s->passiveCritDamageMask&schoolMask)&&(s->allowableClasses&(1u<<(p.classId-1)))&&
        localTalentPrerequisitesReady(p,c,*s)&&localSpellEquipmentReady(p,c,*s)) {
        // a talent with Stances (Predatory Instincts: Cat Form) holds only in that form.
        if(s->passiveRequiredForms){const auto* f=localActiveForm(p);if(!f||f->form<1||f->form>32||!(s->passiveRequiredForms&(1u<<(f->form-1))))continue;}
        percent+=s->passiveCritDamagePct;
    }
    if(p.preyOnTheWeak&&(schoolMask&127u))percent+=localTalentPreyCritDamagePct(p,c); // 4.659 58670, misc 127
    return percent;
}
// the same for a MELEE or RANGED damage class (+100 %): SPELLMOD_CRIT_DAMAGE_BONUS
// on the bonus part (Lethality, Impale, Mortal Shots).
// Unit::CalculateSpellDamageTaken: the doubled amount first takes the caster's
// MOD_CRIT_DAMAGE_BONUS of the spell's schools (AddPct on 2 x damage).
inline uint32_t localSpellMeleeCriticalAmount(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& d,uint32_t amount) {
    uint32_t crit=localMeleeCriticalAmount(amount);
    if(const int32_t bonus=localTalentCritDamageBonusPct(p,c,d.schoolMask?d.schoolMask:1u))
        crit=uint32_t(std::clamp<int64_t>(int64_t(crit)+int64_t(crit)*bonus/100,0,1000000));
    const int32_t pct=localTalentCastModifier(p,c,d,15,true);
    const int32_t flat=localTalentCastModifier(p,c,d,15,false);
    if(!pct&&!flat)return crit;
    const float bonus=(float(int64_t(crit)-int64_t(amount))+float(flat))*(100.f+float(pct))/100.f;
    return uint32_t(std::clamp<int64_t>(int64_t(amount)+int64_t(bonus),0,1000000));
}
// Unit::CalcSpellDuration: a spell whose SpellDuration minimum and
// maximum differ lasts min + (max - min) x points / 5 while the caster holds
// combo points (Rupture 8-16 s, Kidney Shot 1-5 / 2-6 s, Maim 1-5 s).
inline uint32_t localComboDuration(uint32_t minimum,uint32_t maximum,uint8_t points){
    if(!points||maximum==minimum)return minimum;
    return minimum+uint32_t((int64_t(maximum)-int64_t(minimum))*std::min<uint8_t>(points,5)/5);
}
// Aura::CalcMaxDuration: CalcSpellDuration (the points) first, then SPELLMOD_DURATION.
inline uint32_t localSpellDuration(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& cast,uint8_t comboPoints=0) {
    const uint32_t base=cast.durationMaxMs?localComboDuration(cast.durationMs,cast.durationMaxMs,comboPoints):cast.durationMs;
    if(!base)return 0;
    const auto flat=localTalentCastModifier(p,c,cast,1,false);
    const auto pct=localTalentCastModifier(p,c,cast,1,true);
    const int64_t adjusted=std::max(int64_t(0),int64_t(base)+flat);
    // an hour, not ten minutes: Aura::CalcMaxDuration has no ceiling, and
    // the character auras run to an hour (Prayer of Fortitude, Arcane
    // Brilliance) - Power Word: Fortitude's 30 min were cut to 10. The hour is
    // the stat auras' own validation bound; every other container keeps its
    // own, shorter one and refuses a longer duration at the cast.
    // P13 Shirt of Uber Aura 63388: its SpellDuration 548 (3 h) stands - Aura::CalcMaxDuration has no ceiling.
    const int64_t ceiling=cast.itemSpell&&cast.id==63388u&&cast.durationMs==10800000u?int64_t(10800000):int64_t(3600000);
    return uint32_t(std::min(ceiling,adjusted*(100+pct)/100));
}
inline uint32_t localSpellGlobalCooldown(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& cast) {
    if(!cast.globalCooldownMs)return 0;
    const auto flat=localTalentCastModifier(p,c,cast,21,false);
    const auto pct=localTalentCastModifier(p,c,cast,21,true);
    const int64_t adjusted=std::max(int64_t(0),int64_t(cast.globalCooldownMs)+flat);
    return uint32_t(std::min(int64_t(60000),adjusted*(100+pct)/100));
}
inline uint32_t localSpellCastTime(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& cast) {
    // Player::ApplySpellMod: the flat total first, then the summed percentage
    // (2.89: the percentage, a glyph's -100 % Turn Evil, is now read too).
    const int64_t flat=std::max(int64_t(0),int64_t(cast.castTimeMs)+localTalentCastModifier(p,c,cast,10));
    return uint32_t(std::max(int64_t(0),flat*(100+localTalentCastModifier(p,c,cast,10,true))/100));
}
inline uint32_t localChargedSpellCost(const LocalRealmPlayer&,const LocalWorldContent&,const LocalSpellDefinition&,uint32_t,uint32_t* = nullptr);
inline uint32_t localSpellBaseResourceCost(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& cast) {
    if(cast.resourceType==5)return 0; // Rune timers are separate from numeric resources.
    // POWER_HEALTH: ManaCostPercentage of GetCreateHealth, the base health.
    const uint64_t base=uint64_t(cast.mana)+uint64_t(cast.resourceType==0?localBaseMana(p):
        cast.resourceType==kLocalHealthPower?localResourcePools(p,c).baseHealth:p.maxMana)*cast.manaPercent/100;
    const auto percent=100+localTalentCastModifier(p,c,cast,14,true)+localArcaneBlastCostPct(p,c,cast);
    // Source ApplySpellMod(COST) scales the base before adding flat modifiers.
    // DBC rage/runic costs and their flat modifiers use tenths; the local pool
    // stores displayed units. Energy and mana modifiers already use whole units.
    const int32_t unit=(cast.resourceType==1||cast.resourceType==6)?10:1;
    auto schoolCosts=localPreparationSchoolPowerCosts(p,c,cast);
    // a talent's MOD_POWER_COST_SCHOOL_PCT on the cast's first school (UNIT_FIELD_POWER_COST_MULTIPLIER).
    if(!p.dead&&p.classId>=1&&p.classId<=11&&validLocalTalents(p)) {
        unsigned school=0;while(school<6&&!(cast.schoolMask&(1u<<school)))++school;
        if(!cast.schoolMask)school=0;
        for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&s->passiveSchoolCostPct&&
            (s->passiveSchoolCostMask&(1u<<school))&&(s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s))
            schoolCosts.second+=s->passiveSchoolCostPct;
        // a creature view's MOD_POWER_COST_SCHOOL_PCT (Lucifron's Curse 19703), read through its spell.
        for(const auto& a:p.harmfulAuras)if(const auto* s=c.spell(a.spellId);s&&s->npcPlayerSchoolCostPct&&(s->npcPlayerSchoolCostMask&(1u<<school)))
            schoolCosts.second+=int64_t(s->npcPlayerSchoolCostPct)*std::max<int64_t>(1,a.stacks);
        // a timed aura's MOD_POWER_COST_SCHOOL_PCT (The Beast Within's 34471).
        for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
            if(const auto* s=c.spell(a.spellId);s&&s->buffSchoolCostPct&&s->unsupportedReason.empty()&&(s->buffSchoolCostMask&(1u<<school)))
                schoolCosts.second+=s->buffSchoolCostPct;
    }
    // SpellInfo::CalcPowerCost's SPELL_ATTR4_WEAPON_SPEED_COST_SCALING (Shiv): the
    // swinging hand's attack time / 100 before SPELLMOD_COST.
    const int64_t speedCost=cast.costWeaponSpeedScaling&&!p.dead?
        int64_t(std::lround(double(localMeleeSpeed(p,c,cast.requiresOffHand))*1000.0))/100*unit:0;
    const int64_t modified=(int64_t(base)*unit+schoolCosts.first+speedCost)*percent/100+localTalentCastModifier(p,c,cast,14);
    // CalcPowerCost: school flat before SPELLMOD_COST, school percentage last.
    const int64_t raw=schoolCosts.second?int64_t(float(modified)*(1.0f+float(schoolCosts.second)/100.0f)):modified;
    return uint32_t(std::clamp((std::max(int64_t(0),raw)+unit-1)/unit,int64_t(0),int64_t(1000000000)));
}
inline uint32_t localSpellResourceCost(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& cast) {
    return localChargedSpellCost(p,c,cast,localSpellBaseResourceCost(p,c,cast));
}
inline bool learnLocalTalent(LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t id,uint32_t requestedRank,std::string& error){
    auto reject=[&](const std::string& why){error=why;return false;};
    if(requestedRank>4 || !localTalentPointsAvailable(p))return reject("No available talent points or invalid rank");
    const auto* s=localTalentSpell(c,id,uint8_t(requestedRank+1));
    if(!s || p.classId<1 || p.classId>11 || !(s->allowableClasses&(1u<<(p.classId-1))))return reject("Talent does not belong to this class");
    if(!s->unsupportedReason.empty())return reject("Talent unavailable: "+s->unsupportedReason);
    unsigned rank=0,treePoints=0;
    for(auto [other,n]:p.talents){if(other==id)rank=n;if(const auto* v=localTalentSpell(c,other,n);v && v->talentTab==s->talentTab)treePoints+=n;}
    if(rank!=requestedRank || treePoints<unsigned(s->talentRow)*5)return reject("Spend points in earlier tiers first");
    for(size_t i=0;i<3;++i)if(s->talentPrerequisites[i]){
        auto found=std::find_if(p.talents.begin(),p.talents.end(),[&](const auto& t){return t.first==s->talentPrerequisites[i];});
        if(found==p.talents.end() || found->second<s->talentPrerequisiteRanks[i]+1)return reject("Required talent rank is missing");
    }
    auto candidate=p;
    if(const auto* prior=localTalentSpell(c,id,uint8_t(rank)))std::erase(candidate.knownSpells,prior->id);
    if(!s->passive){if(candidate.knownSpells.size()>=LocalGameplay::MaxSpells)return reject("Spellbook is full");candidate.knownSpells.push_back(s->id);}
    // Player::_addSpell / removeSpell: a learn talent's spell_learn_spell
    // children follow the rank (the prior rank's leave, this rank's arrive).
    // and a learned lesson's own lessons (Metamorphosis's 59673).
    const auto lessons=[&](const LocalSpellDefinition& talentSpell){
        std::vector<uint32_t> all;
        for(const auto child:talentSpell.learnSpells)if(child) {
            all.push_back(child);
            if(const auto* lesson=c.spell(child))for(const auto grand:lesson->learnSpells)if(grand)all.push_back(grand);
        }
        return all;};
    if(const auto* prior=localTalentSpell(c,id,uint8_t(rank)))for(const auto child:lessons(*prior))std::erase(candidate.knownSpells,child);
    for(const auto child:lessons(*s))if(std::find(candidate.knownSpells.begin(),candidate.knownSpells.end(),child)==candidate.knownSpells.end()) {
        if(candidate.knownSpells.size()>=LocalGameplay::MaxSpells)return reject("Spellbook is full");
        candidate.knownSpells.push_back(child);
    }
    auto found=std::find_if(candidate.talents.begin(),candidate.talents.end(),[&](const auto& t){return t.first==id;});
    if(found==candidate.talents.end())candidate.talents.emplace_back(id,uint8_t(rank+1));else found->second=uint8_t(rank+1);
    std::sort(candidate.talents.begin(),candidate.talents.end());p=std::move(candidate);error="Talent learned: "+s->name;return true;
}
}

#include "game/local_clearcasting.hpp"
