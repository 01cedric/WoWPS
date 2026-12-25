#pragma once
#include <functional>
#include <array>
#include "game/local_gameplay.hpp"
#include "game/local_item_enchant.hpp"
#include "game/local_proc_rules.hpp"
#include "game/local_ward_ids.hpp"
#include "game/local_aura_presentation.hpp"
#include "game/local_area_aura.hpp"
#include "game/local_spell_ranks.hpp"
#include "game/local_runic_power.hpp"
#include "game/local_rune_aura_snapshot.hpp"
namespace wowee::game {
// local_talents.hpp (included at the end): talent helpers the aura rules read.
inline int32_t localTalentCastModifier(const LocalRealmPlayer&,const LocalWorldContent&,const LocalSpellDefinition&,uint8_t,bool);
inline const LocalSpellDefinition* localTalentSpell(const LocalWorldContent&,uint32_t,uint8_t);
inline bool validLocalTalents(const LocalRealmPlayer&);
inline bool localTalentPrerequisitesReady(const LocalRealmPlayer&,const LocalWorldContent&,const LocalSpellDefinition&);
inline uint8_t nextLocalAuraStack(uint32_t oldSpell,uint8_t oldStacks,const LocalSpellDefinition& d) {
    return uint8_t(std::min(unsigned(std::max(uint8_t(1),d.maxAuraStacks)),
        oldSpell==d.id?unsigned(oldStacks)+1:1u));
}
inline uint32_t localStackedAuraAmount(uint32_t amount,uint8_t stacks) {
    return uint32_t(std::min(uint64_t(amount)*stacks,uint64_t(1000000)));
}
inline bool validLocalStatAuras(const LocalRealmPlayer& p) {
    if(p.statAuras.size()>kLocalMaxStatAuras)return false;
    for(size_t i=0;i<p.statAuras.size();++i){const auto& a=p.statAuras[i];
        if(!a.stacks||!a.spellId||!a.remainingMs||(a.remainingMs>(a.spellId==63388u?10800000u:7200000u)/* P13 Shirt of Uber Aura's 3 h */&&a.remainingMs!=kLocalIndefiniteStatAuraMs)||a.absorbRemaining>1000000||
           a.procCooldownMs>60000||a.manaRegenRemainder>=5000||a.procAmountSnapshot>1000000||a.buffArmorSnapshot>1000000||
           (a.hasProcAmountSnapshot!=(a.procAmountSnapshot!=0))||
           a.reflectChanceBasisPointsSnapshot>10000||
           (a.reflectChanceBasisPointsSnapshot&&!localWardIdProfile(a.spellId))||a.casterLevel>100||a.effectModPct>1000||a.effectModFlat>1000||!validLocalRuneAuraSnapshot(a))return false;
        for(size_t j=0;j<i;++j)if(p.statAuras[j].spellId==a.spellId)return false;
    }return true;
}
/// 3.48 one effect's amount of a stat system buff as the aura holds it:
/// SpellEffectInfo::CalcValue - the base points (with the one die), the
/// RealPointsPerLevel term of the caster's level at application (clamped to
/// BaseLevel..MaxLevel, less max(BaseLevel, SpellLevel)) - then
/// Player::ApplySpellMod's SPELLMOD_ALL_EFFECTS percentage
/// (float(value) x (1 + pct / 100)), truncated to int32.
// with an explicit RealPointsPerLevel (a Well Fed's per-effect scale).
// P15 the application's die roll (LocalSpellDefinition::amountDieSides) on a positive amount.
inline int64_t localStatAuraRolledBase(const LocalStatAura& a,const LocalSpellDefinition& d,int32_t base) {
    return d.amountDieSides>1&&a.hasProcAmountSnapshot&&base>0?int64_t(base)+int64_t(std::min<uint32_t>(a.procAmountSnapshot,d.amountDieSides-1u)):int64_t(base);
}
inline int64_t localStatAuraEffectAmountScaled(const LocalStatAura& a,const LocalSpellDefinition& d,int32_t base,float scale) {
    int64_t points=localStatAuraRolledBase(a,d,base);
    if(scale!=0.f&&a.casterLevel) {
        int32_t level=a.casterLevel;
        if(level>int32_t(d.maxLevel)&&d.maxLevel>0)level=int32_t(d.maxLevel);
        else if(level<int32_t(d.baseLevel))level=int32_t(d.baseLevel);
        level-=int32_t(std::max<uint32_t>(d.baseLevel,d.spellLevel));
        points+=int32_t(float(level)*scale);
    }
    float value=float(points+(points>0?int64_t(a.effectModFlat):0));
    if(a.effectModPct)value*=1.0f+float(a.effectModPct)/100.0f;
    return std::clamp<int64_t>(int64_t(int32_t(std::clamp(value,-1.0e6f,1.0e6f))),-1000000,1000000);
}
inline int64_t localStatAuraEffectAmount(const LocalStatAura& a,const LocalSpellDefinition& d,int32_t base,bool perLevel) {
    int64_t points=localStatAuraRolledBase(a,d,base);
    if(perLevel&&d.buffPerLevel!=0.f&&a.casterLevel) {
        int32_t level=a.casterLevel;
        if(level>int32_t(d.maxLevel)&&d.maxLevel>0)level=int32_t(d.maxLevel);
        else if(level<int32_t(d.baseLevel))level=int32_t(d.baseLevel);
        level-=int32_t(std::max<uint32_t>(d.baseLevel,d.spellLevel));
        points+=int32_t(float(level)*d.buffPerLevel);
    }
    float value=float(points+(points>0?int64_t(a.effectModFlat):0)); // 4.184 Player::ApplySpellMod: flat first
    if(a.effectModPct)value*=1.0f+float(a.effectModPct)/100.0f;
    return std::clamp<int64_t>(int64_t(int32_t(std::clamp(value,-1.0e6f,1.0e6f))),-1000000,1000000);
}
/// 3.48 a mana regeneration aura's amount per 5 s: a stat system buff's
/// snapshot, a reactive shield's own amount.
inline uint32_t localStatAuraManaPer5(const LocalStatAura& a,const LocalSpellDefinition& d) {
    if(d.foodMaxMana)return a.hasProcAmountSnapshot?a.procAmountSnapshot:0u; // 4.207 the application's 20 % of maximum mana
    return d.manaPer5?uint32_t(std::clamp<int64_t>(localStatAuraEffectAmount(a,d,int32_t(std::min<uint32_t>(d.manaPer5,1000000)),false),0,1000000)):0;
}
/// Unit::SpellHealingBonusTaken's percentages on a character (3.80 as the
/// reference): TakenTotalMod 1.0f, AddPct of GetMaxNegativeAuraModifier(
/// SPELL_AURA_MOD_HEALING_PCT) - the strongest creature view (Mortal Strike),
/// not their sum - then AddPct of GetMaxPositiveAuraModifier - the strongest
/// of the character's timed buffs as the aura holds it (Demon Skin, Demon
/// Armor; SPELLMOD_ALL_EFFECTS: Demonic Aegis) - and uint32(max(float(heal) x
/// TakenTotalMod, 0)). No MOD_HEALING, MOD_HOT_PCT, MOD_HEALING_RECEIVED or
/// Tenacity has a producer here.
inline float localPlayerHealingTakenMod(const LocalRealmPlayer& p,const LocalWorldContent& c){
    int32_t minval=0,maxval=0;
    for(const auto& a:p.harmfulAuras)minval=std::min<int32_t>(minval,std::max<int32_t>(-100,a.healingPct));
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&d->buffHealingTakenPct>0)
            maxval=std::max<int32_t>(maxval,int32_t(localStatAuraEffectAmount(a,*d,d->buffHealingTakenPct,false))*std::max<int32_t>(1,std::min(a.stacks,d->maxAuraStacks))); // 4.541 times the stacks
    // Improved Devotion Aura's 63514: MOD_HEALING_PCT of the paladin's EFFECT2 modifier.
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId&&a.spellId==63514&&a.hasProcAmountSnapshot)
        maxval=std::max<int32_t>(maxval,int32_t(std::min<uint32_t>(a.procAmountSnapshot,100)));
    // Blood Presence's zero MOD_HEALING_PCT (EFFECT2) raised by Improved Blood Presence's SPELLMOD_EFFECT2.
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId&&a.spellId==48266)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty())maxval=std::max<int32_t>(maxval,localTalentCastModifier(p,c,*d,12,false));
    // Frenzied Regeneration's zero MOD_HEALING_PCT (EFFECT3) raised by Glyph of Frenzied
    // Regeneration's SPELLMOD_EFFECT3 +20 while the regeneration lasts.
    const bool frenzyGlyph=std::any_of(p.glyphs.begin(),p.glyphs.end(),[&](uint32_t id){const auto* g=id?c.glyph(id):nullptr;return g&&g->spellId==54810;}); // Unit::HasAura(54810)
    if(!p.dead&&frenzyGlyph)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&d->rageToHealthMs)maxval=std::max<int32_t>(maxval,20);
    // a talent rank's MOD_HEALING_PCT, the same maximum (the talent index lookup inline).
    if(!p.dead&&c.talentIndexReady&&p.classId>=1&&p.classId<=11)for(auto [id,rank]:p.talents) {
        const std::array<uint32_t,3> key{id,rank,0};
        const auto found=std::lower_bound(c.talentSpellIndex.begin(),c.talentSpellIndex.end(),key);
        if(found==c.talentSpellIndex.end()||(*found)[0]!=id||(*found)[1]!=rank)continue;
        if(const auto* d=c.spell((*found)[2]);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveHealingTakenPct&&(d->allowableClasses&(1u<<(p.classId-1))))
            maxval=std::max<int32_t>(maxval,d->passiveHealingTakenPct);
        // Nurturing Instinct's 47179 / 47180 while the druid is in Cat Form.
        if(const auto* d=c.spell((*found)[2]);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveNurturingCatHealPct&&p.formSpellId)
            if(const auto* f=c.spell(p.formSpellId);f&&f->formId==1)maxval=std::max<int32_t>(maxval,d->passiveNurturingCatHealPct);
    }
    // a raid aura's MOD_HEALING_PCT (Tree of Life's 34123): GetMaxPositiveAuraModifier.
    if(!p.dead)for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile&&a.amount)
            for(unsigned k=0;k<3;++k)if(((a.effectMask>>k)&1u)&&d->areaAuraTypes[k]==118)maxval=std::max<int32_t>(maxval,int32_t(std::min<uint32_t>(a.amount,100)));
    float mod=1.0f;
    if(minval)mod+=mod*float(minval)/100.0f;
    if(maxval)mod+=mod*float(maxval)/100.0f;
    return mod;
}
/// 4.720 Unit::SpellHealingBonusTaken's GetTotalAuraMultiplier(SPELL_AURA_MOD_HEALING_RECEIVED) over the auras the
/// healer cast whose effect class mask holds the heal (Grace), each its amount x stacks.
inline uint32_t localHealingReceivedFrom(const LocalRealmPlayer& p,const LocalWorldContent& c,uint64_t healer,const LocalSpellDefinition& spell,uint32_t amount){
    if(p.dead||!healer||!amount)return amount;
    float mod=1.0f;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId&&(a.casterGuid?a.casterGuid:p.guid)==healer)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&d->buffHealingReceivedPct&&d->spellFamily==spell.spellFamily&&
           ((d->buffHealingReceivedMask[0]&spell.spellFamilyFlags[0])||(d->buffHealingReceivedMask[1]&spell.spellFamilyFlags[1])||(d->buffHealingReceivedMask[2]&spell.spellFamilyFlags[2])))
            mod*=std::max(0.0f,1.0f+float(int32_t(d->buffHealingReceivedPct)*std::max<int32_t>(1,std::min(a.stacks,d->maxAuraStacks)))/100.0f);
    return uint32_t(std::clamp(float(amount)*mod,0.0f,4.0e9f));
}
inline uint32_t localPlayerHealingTaken(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t amount){
    return uint32_t(std::clamp(float(int32_t(std::min<uint32_t>(amount,0x7fffffffu)))*localPlayerHealingTakenMod(p,c),0.0f,4.0e9f));
}
/// 4.24 GetTotalAuraModifierByMiscMask of SPELL_AURA_MOD_HEALING (healing) or
/// SPELL_AURA_MOD_DAMAGE_TAKEN on a character's timed buffs whose MiscValue
/// meets the school mask (Amplify / Dampen Magic), each amount as the aura
/// holds it (SPELLMOD_ALL_EFFECTS at its creation).
inline int64_t localPlayerTakenFlat(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t schoolMask,bool healing){
    int64_t total=0;
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive) {
            const int32_t amount=healing?d->buffHealingTakenFlat:d->buffDamageTakenFlat;
            const uint32_t mask=healing?d->buffHealingTakenFlatMask:d->buffDamageTakenFlatMask;
            if(amount&&(mask&schoolMask))total+=localStatAuraEffectAmount(a,*d,amount,false)*std::max<int64_t>(1,std::min(a.stacks,d->maxAuraStacks)); // P13 x stacks (Fecundity)
        }
    // a creature's MOD_HEALING on the character (Touch of the Forgotten 32858): its amount times the stacks.
    if(!p.dead&&healing)for(const auto& a:p.harmfulAuras)if(const auto* d=c.spell(a.spellId);d&&d->npcPlayerHealingTakenFlat&&(d->npcPlayerHealingTakenMask&schoolMask))
        total+=int64_t(d->npcPlayerHealingTakenFlat)*std::max<int32_t>(1,a.stacks);
    return std::clamp<int64_t>(total,-1000000,1000000);
}
/// P13 GetTotalAuraModifier(SPELL_AURA_MOD_MELEE_DAMAGE_TAKEN) of a character's timed buffs (the crab figurines), each amount
/// as the aura holds it.
inline int64_t localPlayerMeleeTakenFlat(const LocalRealmPlayer& p,const LocalWorldContent& c){
    int64_t total=0;
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&d->buffMeleeTakenFlat)
            total+=localStatAuraEffectAmount(a,*d,d->buffMeleeTakenFlat,false);
    return std::clamp<int64_t>(total,-1000000,1000000);
}
/// 4.380 an item child's FLY on the character, and its largest MOD_INCREASE_FLIGHT_SPEED.
inline std::pair<bool,uint16_t> localPlayerItemFlight(const LocalRealmPlayer& p,const LocalWorldContent& c){
    std::pair<bool,uint16_t> out{false,0};
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&d->buffFly){out.first=true;out.second=std::max(out.second,d->buffFlightSpeedPct);}
    return out;
}
/// 4.378 GetTotalAuraMultiplierByMiscMask(SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN) of a
/// character's timed buffs on some schools (Sleepy), the percentage to add.
inline int32_t localPlayerSchoolTakenPct(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t schoolMask){
    float factor=1.f;
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&d->buffSchoolTakenPct&&(d->buffSchoolTakenMask&schoolMask))
            factor*=1.f+float(d->buffSchoolTakenPct)/100.f;
    return int32_t(std::lround((std::min(factor,11.f)-1.f)*100.f));
}
/// 4.52 GetTotalAuraModifierByMiscMask(SPELL_AURA_MOD_ATTACKER_SPELL_HIT_CHANCE)
/// of a character's timed buffs on the spell's schools (Cloak of Shadows).
inline int32_t localPlayerAttackerSpellHit(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t schoolMask){
    int32_t total=0;
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&d->buffAttackerSpellHitPct&&(d->buffAttackerSpellHitMask&schoolMask))
            total+=d->buffAttackerSpellHitPct;
    return std::clamp(total,-1000,1000);
}
/// 4.139 the character's timed SPELL_AURA_MOD_RATING of one CombatRating
/// (HandleModRating: ApplyRatingMod for every rating of the aura's mask).
inline int32_t localTimedRating(const LocalRealmPlayer& p,const LocalWorldContent& c,unsigned rating) {
    int64_t total=0;
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&((d->buffRatingMask>>rating)&1u))
            total+=int64_t(localStatAuraEffectAmountScaled(a,*d,d->buffRating,d->buffRatingPerLevel))* // 4.208 a Well Fed's scale
                std::max<int64_t>(1,std::min(a.stacks,d->maxAuraStacks)); // P13 times the stacks (Brittle Armor 24575's defense rating)
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&((d->buffRating2Mask>>rating)&1u))
            total+=localStatAuraEffectAmountScaled(a,*d,d->buffRating2,0.f)*std::max<int64_t>(1,std::min(a.stacks,d->maxAuraStacks)); // P13 the second rating effect
    // the worn enchantments' hit / crit / resilience / haste ratings of every attack type.
    if(rating<25)total+=localItemEnchantTotals(p,c).combatRatings[rating];
    return int32_t(std::clamp<int64_t>(total,-1000000,1000000));
}
/// 3.49 Unit::GetResistance(school) of a character, schools 1..6 (holy to
/// arcane): SPELL_AURA_MOD_RESISTANCE_EXCLUSIVE from its timed buffs - the
/// highest amount per school, BASE_VALUE (HandleAuraModResistanceExclusive) -
/// plus the creature views' SPELL_AURA_MOD_RESISTANCE (TOTAL_VALUE). There is
/// no equipment resistance in this build's item catalog.
inline std::array<uint16_t,6> localPlayerResistances(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    std::array<int64_t,6> exclusive{};
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&d->buffResistMask) {
            const auto amount=localStatAuraEffectAmount(a,*d,d->buffResistExclusive,false);
            for(unsigned school=1;school<7;++school)if((d->buffResistMask>>school)&1u)exclusive[school-1]=std::max(exclusive[school-1],amount);
        }
    // a self buff's MOD_RESISTANCE (Mage Armor) adds TOTAL_VALUE on top.
    std::array<int64_t,6> additive{};
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&d->buffResistAddMask) {
            auto amount=localStatAuraEffectAmount(a,*d,d->buffResistAdd,false)*std::max<int64_t>(1,std::min(a.stacks,d->maxAuraStacks)); // 4.730 x stacks (Acclimation)
            // Arcane Shielding: the mage's SPELLMOD_EFFECT1 percentage on her Mage Armor's MOD_RESISTANCE.
            if(d->mageArmorGroup&&(!a.casterGuid||a.casterGuid==p.guid))if(const auto pct=localTalentCastModifier(p,c,*d,3,true))
                amount=int64_t(float(amount)*(1.f+float(pct)/100.f));
            for(unsigned school=1;school<7;++school)if((d->buffResistAddMask>>school)&1u)additive[school-1]+=amount;
        }
    // Magic Absorption's MOD_RESISTANCE of fire, nature, frost, shadow and arcane (misc 124): base 0 plus
    // RealPointsPerLevel 0.5/1 x (level - SpellLevel 1), truncated (SpellEffectInfo::CalcBaseValue).
    if(!p.dead&&p.classId==8&&validLocalTalents(p))
        for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&
            s->passiveMagicAbsorptionTenthsPerLevel&&localTalentPrerequisitesReady(p,c,*s)) {
            const int64_t amount=int64_t(std::max(0,int(p.level)-1))*s->passiveMagicAbsorptionTenthsPerLevel/10;
            for(unsigned school=2;school<7;++school)additive[school-1]+=amount;
            break;
        }
    // an enchantment's ITEM_ENCHANTMENT_TYPE_RESISTANCE (a cloak's): TOTAL_VALUE.
    if(!p.dead){const auto enchants=localItemEnchantTotals(p,c);for(size_t school=0;school<6;++school)additive[school]+=enchants.resist[school];}
    // an area aura's MOD_RESISTANCE_EXCLUSIVE (a paladin's resistance
    // aura, Aspect of the Wild) competes with the timed buffs' for the highest.
    const auto area=localAreaAuraExclusiveResistances(p,c);
    for(size_t school=0;school<6;++school)exclusive[school]=std::max(exclusive[school],area[school]);
    std::array<uint16_t,6> out{};
    for(unsigned school=1;school<7;++school)
        out[school-1]=uint16_t(std::clamp<int64_t>(exclusive[school-1]+additive[school-1]+localPlayerViewModifiers(p,1u<<school).resistance,0,65535));
    return out;
}
/// 3.46 the stat system's timed buffs on a character (Unit::HandleStatModifier):
/// SPELL_AURA_MOD_STAT and MOD_ATTACK_POWER / MOD_RANGED_ATTACK_POWER add to
/// TOTAL_VALUE, MOD_TOTAL_STAT_PERCENTAGE multiplies every stat's TOTAL_PCT
/// (ApplyPercentModFloatVar, one factor per aura).
// rangedSpeed: the product of 100 / (100 + x) over the SPELL_AURA_MOD_RANGED_HASTE
// amounts (Unit::ApplyAttackTimePercentMod for each aura, m_modAttackSpeedPct[RANGED_ATTACK]).
struct LocalTimedBuffTotals { std::array<int64_t,5> stats{}; int64_t attackPower=0,rangedAttackPower=0,dodgePct=0,attackerRangedHitPct=0,attackerMeleeHitPct=0,blockPct=0,parryPct=0,deflectPct=0,blockValueFlat=0; float statMultiplier=1.f,blockValueMultiplier=1.f,rangedSpeed=1.f,attackPowerMultiplier=1.f,rangedAttackPowerMultiplier=1.f; std::array<float,5> statMultiplierEach{1.f,1.f,1.f,1.f,1.f}; std::array<float,5> baseStatMultiplierEach{1.f,1.f,1.f,1.f,1.f}; /* P14 BASE_PCT */ };
inline LocalTimedBuffTotals localTimedBuffTotals(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    LocalTimedBuffTotals t;
    if(p.dead)return t;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive) {
            const int64_t stacks=std::min(a.stacks,d->maxAuraStacks);
            for(size_t i=0;i<5;++i)if(d->buffStats[i])t.stats[i]+=localStatAuraEffectAmountScaled(a,*d,d->buffStats[i],d->buffStatPerLevel[i]!=0.f?d->buffStatPerLevel[i]:d->buffPerLevel)*stacks; // 4.208 per stat
            if(d->buffAttackPower)t.attackPower+=localStatAuraEffectAmount(a,*d,d->buffAttackPower,true)*stacks;
            if(d->buffAttackPowerPct)t.attackPowerMultiplier*=std::max(0.f,1.f+float(localStatAuraEffectAmount(a,*d,d->buffAttackPowerPct,false))/100.f); // Aspect of the Beast (4.185 its snapshot: Glyph of the Beast)
            if(d->buffRangedAttackPowerPct)t.rangedAttackPowerMultiplier*=std::max(0.f,1.f+float(localStatAuraEffectAmount(a,*d,d->buffRangedAttackPowerPct,false))/100.f); // 4.897
            if(d->buffRangedAttackPower)t.rangedAttackPower+=localStatAuraEffectAmount(a,*d,d->buffRangedAttackPower,true)*stacks*
                (100+(d->spellFamily==9&&p.classId==3&&(!a.casterGuid||a.casterGuid==p.guid)?localTalentCastModifier(p,c,*d,3,true):0))/100; // 4.799 Aspect Mastery: EFFECT1 +30 % (Hawk, Dragonhawk)
            if(d->buffStatPct&&stacks)t.statMultiplier*=float(100+localStatAuraEffectAmount(a,*d,d->buffStatPct,false))/100.f;
            // a MOD_TOTAL_STAT_PERCENTAGE of one stat (Greater Blessing of Sanctuary's 67480).
            // P14 a MOD_PERCENT_STAT (BASE_PCT) of the character's own buff (Mark of Bite 34906): the multipliers multiply.
            for(size_t i=0;i<5;++i)if(d->buffBaseStatPct[i]&&stacks)t.baseStatMultiplierEach[i]*=std::max(0.f,float(100+d->buffBaseStatPct[i]))/100.f;
            for(size_t i=0;i<5;++i)if(d->buffStatPctEach[i]&&stacks)t.statMultiplierEach[i]*=float(100+((d->id==61261&&a.hasProcAmountSnapshot)?int32_t(a.procAmountSnapshot)/* 4.749 */:d->buffStatPctEach[i]))/100.f;
            if(d->buffRangedHastePct)for(int64_t k=0;k<stacks;++k){const auto pct=localStatAuraEffectAmount(a,*d,d->buffRangedHastePct,false);if(pct>-100)t.rangedSpeed*=100.f/float(100+pct);}
            if(d->id==6150&&a.hasProcAmountSnapshot)t.rangedSpeed*=100.f/float(100+std::min<uint32_t>(a.procAmountSnapshot,1000)); // 4.798 Quick Shots
            if(d->id==63531&&a.hasProcAmountSnapshot)t.rangedSpeed*=100.f/float(100+((a.procAmountSnapshot>>8)&0xffu)); // 4.832 Swift Retribution
            // 3.63; 4.662 the holder's SPELLMOD_EFFECT1 flat on her own dodge aspect (Improved Aspect of the Monkey).
            if(d->buffDodgePct)t.dodgePct+=(localStatAuraEffectAmount(a,*d,d->buffDodgePct,false)+
                ((!a.casterGuid||a.casterGuid==p.guid)?localTalentCastModifier(p,c,*d,3,false):0))*stacks;
            if(d->strikeSelfDodgePct)t.dodgePct+=d->strikeSelfDodgePct; // 4.303 Ghostly Strike
            if(d->buffAttackerRangedHitPct)t.attackerRangedHitPct+=localStatAuraEffectAmount(a,*d,d->buffAttackerRangedHitPct,false)*stacks; // 4.31
            if(d->buffAttackerMeleeHitPct)t.attackerMeleeHitPct+=localStatAuraEffectAmount(a,*d,d->buffAttackerMeleeHitPct,false)*stacks; // 4.686
            if(d->buffBlockPct)t.blockPct+=localStatAuraEffectAmount(a,*d,d->buffBlockPct,false)*stacks; // 4.36 Holy Shield
            if(d->buffParryPct)t.parryPct+=localStatAuraEffectAmount(a,*d,d->buffParryPct,false)*stacks; // 4.54 Deterrence
            if(d->buffDeflectPct)t.deflectPct+=localStatAuraEffectAmount(a,*d,d->buffDeflectPct,false)*stacks; // 4.54 Deterrence
            // HandleAuraModShieldBlockValue: HandleBaseModValue(SHIELD_BLOCK_VALUE, FLAT_MOD) per application.
            if(d->buffBlockValueFlat)t.blockValueFlat+=localStatAuraEffectAmount(a,*d,d->buffBlockValueFlat,false)*stacks;
            // HandleBaseModValue(SHIELD_BLOCK_VALUE, PCT_MOD): ApplyPercentModFloatVar per application.
            if(d->buffBlockValuePct)for(int64_t k=0;k<stacks;++k){const auto pct=localStatAuraEffectAmount(a,*d,d->buffBlockValuePct,false);if(pct>-100)t.blockValueMultiplier*=float(100+pct)/100.f;}
        }
    // a totem's raid aura of SPELL_AURA_MOD_STAT (Strength of Earth):
    // each of its MOD_STAT effects adds the application's amount to its
    // stat's TOTAL_VALUE (HandleAuraModStat), the marker effects nothing.
    for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile)
            for(unsigned k=0;k<3;++k)if(((a.effectMask>>k)&1u)&&d->areaAuraTypes[k]==29&&d->areaAuraMiscValues[k]<5)
                t.stats[d->areaAuraMiscValues[k]]+=a.amount;
    // a party aura's MOD_ATTACK_POWER_PCT / MOD_RANGED_ATTACK_POWER_PCT
    // (Trueshot Aura): UNIT_MOD_ATTACK_POWER(_RANGED)'s TOTAL_PCT.
    for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile&&a.amount)
            for(unsigned k=0;k<3;++k)if((a.effectMask>>k)&1u) {
                if(d->areaAuraTypes[k]==166)t.attackPowerMultiplier*=1.f+float(a.amount)/100.f;
                else if(d->areaAuraTypes[k]==167)t.rangedAttackPowerMultiplier*=1.f+float(a.amount)/100.f;
            }
    for(auto& v:t.stats)v=std::clamp<int64_t>(v,-1000000,1000000);
    t.attackPower=std::clamp<int64_t>(t.attackPower,-1000000,1000000);t.rangedAttackPower=std::clamp<int64_t>(t.rangedAttackPower,-1000000,1000000);
    t.dodgePct=std::clamp<int64_t>(t.dodgePct,-100,100);
    t.attackerRangedHitPct=std::clamp<int64_t>(t.attackerRangedHitPct,-100,100);
    t.attackerMeleeHitPct=std::clamp<int64_t>(t.attackerMeleeHitPct,-100,100);
    return t;
}
/// 3.83 the SPELL_GROUP_STACK_RULE_EXCLUSIVE_SAME_EFFECT group an aura's `aura`
/// type joins (SpellMgr::AddSameEffectStackRuleSpellGroups through the first
/// rank): 1022 for Windfury Totem's MOD_MELEE_HASTE, 1105 for Mana Spring's and
/// the Blessings of Wisdom's MOD_POWER_REGEN; 0 for none. A group whose type
/// the reference leaves unspecified counts as none (the importer refuses it).
inline uint32_t localAuraSameEffectGroup(const LocalSpellDefinition& d,uint32_t aura) {
    const auto group=localSameEffectGroupFor(d.firstRankSpell?d.firstRankSpell:d.id,aura);
    return group==kLocalSameEffectUnspecified?0u:group;
}
/// 3.83 AuraEffect::HandleModMeleeSpeedPct of a totem's raid aura (Windfury
/// Totem's 8515, SPELL_AURA_MOD_MELEE_HASTE): every effective application
/// divides both melee attack times by 1 + amount / 100
/// (Unit::ApplyAttackTimePercentMod); of one EXCLUSIVE_SAME_EFFECT group only
/// the strongest applies - an equal or larger group-mate holds a newcomer off
/// (Unit::GetHighestExclusiveSameEffectSpellGroupValue). The product of the
/// factors; 1 without any.
inline double localAreaMeleeHasteFactor(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    double factor=1;
    std::array<std::pair<uint32_t,int64_t>,kLocalMaxAreaAuraApplications> groups{};size_t count=0;
    for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile)
            for(unsigned k=0;k<3;++k)if(((a.effectMask>>k)&1u)&&d->areaAuraTypes[k]==138&&a.amount) {
                const auto group=localAuraSameEffectGroup(*d,138);
                if(!group){factor*=1+double(a.amount)/100;continue;}
                size_t i=0;while(i<count&&groups[i].first!=group)++i;
                if(i==count){if(count>=groups.size())continue;groups[count++]={group,int64_t(a.amount)};}
                else groups[i].second=std::max<int64_t>(groups[i].second,a.amount);
            }
    for(size_t i=0;i<count;++i)factor*=1+double(groups[i].second)/100;
    return factor;
}
/// 3.83 Player::UpdateManaRegen's SPELL_AURA_MOD_POWER_REGEN on POWER_MANA
/// (GetTotalAuraModifierByMiscValue with AddSameEffectStackRuleSpellGroups):
/// of an EXCLUSIVE_SAME_EFFECT group (1105: Mana Spring, the Blessings of
/// Wisdom) only the strongest member's amount counts. The strongest stat aura
/// of `group` (a Blessing's mana per five as the aura holds it) ...
inline uint32_t localStatManaPer5InGroup(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t group) {
    uint32_t best=0;
    if(!group)return 0;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->manaPer5&&d->unsupportedReason.empty()&&!d->passive&&localAuraSameEffectGroup(*d,85)==group)
            best=std::max(best,localStackedAuraAmount(localStatAuraManaPer5(a,*d),std::min(a.stacks,d->maxAuraStacks)));
    return best;
}
/// ... and the strongest totem raid aura's of it (misc POWER_MANA).
inline uint32_t localAreaManaPer5InGroup(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t group) {
    uint32_t best=0;
    for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile)
            for(unsigned k=0;k<3;++k)if(((a.effectMask>>k)&1u)&&d->areaAuraTypes[k]==85&&d->areaAuraMiscValues[k]==0&&
                                         localAuraSameEffectGroup(*d,85)==group)best=std::max(best,a.amount);
    return best;
}
/// The totems' mana per five that counts on `p`: each group's strongest
/// application where it outweighs the group's stat aura (an equal one leaves
/// the stat aura counting - the same amount either way), and every ungrouped
/// application's in full.
inline uint32_t localAreaManaPer5(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    uint64_t total=0;
    std::array<uint32_t,kLocalMaxAreaAuraApplications> seen{};size_t count=0;
    for(const auto& a:p.areaAuras)if(localAreaAuraApplies(p,a))
        if(const auto* d=c.spell(a.spellId);d&&d->areaAuraProfile)
            for(unsigned k=0;k<3;++k)if(((a.effectMask>>k)&1u)&&d->areaAuraTypes[k]==85&&d->areaAuraMiscValues[k]==0) {
                const auto group=localAuraSameEffectGroup(*d,85);
                if(!group){total+=a.amount;continue;}
                if(std::find(seen.begin(),seen.begin()+std::ptrdiff_t(count),group)!=seen.begin()+std::ptrdiff_t(count)||count>=seen.size())continue;
                seen[count++]=group;
                const auto area=localAreaManaPer5InGroup(p,c,group);
                if(area>localStatManaPer5InGroup(p,c,group))total+=area;
            }
    return uint32_t(std::min<uint64_t>(total,1000000));
}
/// Whether a stat aura's mana per five counts: its group's strongest totem
/// application does not outweigh it.
inline bool localStatManaPer5Counts(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalStatAura& a,const LocalSpellDefinition& d) {
    const auto group=localAuraSameEffectGroup(d,85);
    return !group||localAreaManaPer5InGroup(p,c,group)<=localStackedAuraAmount(localStatAuraManaPer5(a,d),std::min(a.stacks,d.maxAuraStacks));
}
inline uint32_t localStatAuraBonus(const LocalRealmPlayer& p,const LocalWorldContent& c,bool armor){
    uint64_t value=0;
    if(p.dead)return 0;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive)
            value+=localStackedAuraAmount(armor?(d->buffArmor?(a.buffArmorSnapshot?std::min(a.buffArmorSnapshot,uint32_t(std::min(uint64_t(1000000),uint64_t(d->buffArmor)*11))):d->buffArmor):0):
                d->buffHealth+(d->buffMaxHealth?uint32_t(std::max<int64_t>(0,localStatAuraEffectAmount(a,*d,int32_t(d->buffMaxHealth),false))):0u)+
                (d->healthPctAtCast&&a.hasProcAmountSnapshot?a.procAmountSnapshot:0u),std::min(a.stacks,d->maxAuraStacks)); // 4.295
    return uint32_t(std::min(value,uint64_t(1000000)));
}
// Damage enters after armor. Ordinary absorbs precede mana-powered absorbs,
// independently of application order. Order within each category stays stable.
// AMS blocks new harmful magic auras, not their direct damage or already
// running periodic ticks. Its reference script additionally immunizes Cyclone.
inline bool localAntiMagicAuraImmunity(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& incoming) {
    if(incoming.npcPositive||incoming.sourceNoImmunities)return false;
    for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&d->antiMagicAbsorbPct&&!d->antiMagicZoneAbsorb&&
           (incoming.id==33786||(d->absorbSchoolMask&incoming.schoolMask)))return true;
    return false;
}
// Frost Warding's chance (its EFFECT1 CalcValue) for the mage who learned it, else 0.
inline uint8_t localFrostWardingChance(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(p.classId!=8||p.dead||!validLocalTalents(p))return 0;
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passiveFrostWardingChance&&s->unsupportedReason.empty()&&localTalentPrerequisitesReady(p,c,*s))
        return s->passiveFrostWardingChance;
    return 0;
}
// `wardingRoll` (0-99, 100 for none): the roll spell_mage_fire_frost_ward::Absorb makes against Frost Warding.
// 4.1509 `healThrough` is the realm's Unit::CalcHealAbsorb (LocalGameplay::Impl::healAbsorb): Guardian Spirit's 48153 heal
// is a Unit::HealBySpell like every other heal, so a SCHOOL_HEAL_ABSORB aura takes its part. Empty: no heal absorb.
inline uint32_t localAbsorbDamage(LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t damage,uint32_t school,uint32_t wardingRoll=100,
                                  const std::function<uint32_t(LocalRealmPlayer&,uint64_t)>& healThrough={}){
    if(p.dead)return damage;
    // spell_dk_will_of_the_necropolis: the passive (applied at login, ahead
    // of every other absorb) takes its pct of a hit that would leave the knight
    // below the talent's health floor, or that lands while already below it.
    if(p.classId==6&&damage)for(const auto id:p.knownSpells)if(const auto* d=c.spell(id);d&&d->necropolisAbsorbPct&&d->necropolisHealthPct&&d->unsupportedReason.empty()) {
        const int64_t remaining=int64_t(p.health)-int64_t(damage),floor=int64_t(uint64_t(p.maxHealth)*d->necropolisHealthPct/100);
        if(remaining<floor)damage-=uint32_t(uint64_t(damage)*d->necropolisAbsorbPct/100);
        break;
    }
    p.shieldAbsorbedTransient=0;p.mageAbsorbedTransient=0;p.iceBarrierBrokenTransient=false;p.shieldBrokenCasterTransient=0;
    for(unsigned category=0;category<2&&damage;++category)for(auto& a:p.statAuras){
        if(!damage)break;
        if(!a.remainingMs||a.mapId!=p.mapId||a.instanceId!=p.instanceId)continue;
        const auto* d=c.spell(a.spellId);
        if(!d||!d->unsupportedReason.empty()||!validLocalProc(*d)||!d->buffAbsorb||!(d->absorbSchoolMask&school)||
           unsigned(d->manaPerAbsorbMilli!=0)!=category)continue;
        // Wards store the caster-scaled absorb amount at application time.
        // Clamping that snapshot to raw DBC base points would erase spell power.
        // so do the scripted absorbs (Power Word: Shield, Ice Barrier).
        const auto absorbLimit=d->wardProfile||d->scriptedAbsorb||d->antiMagicAbsorbPct||d->absorbPerLevel!=0.f||d->customAbsorbAmount?1000000u:
            localStackedAuraAmount(d->buffAbsorb,std::min(a.stacks,d->maxAuraStacks));
        a.absorbRemaining=std::min(a.absorbRemaining,absorbLimit);
        // the self shell's absorbPct is EFFECT_0's CalcValue: ApplyEffectModifiers (Magic Suppression's EFFECT1 flat).
        const uint32_t shellPct=d->antiMagicAbsorbPct&&!d->antiMagicZoneAbsorb?
            uint32_t(std::clamp<int32_t>(int32_t(d->antiMagicAbsorbPct)+localTalentCastModifier(p,c,*d,3,false),0,100)):d->antiMagicAbsorbPct;
        auto absorbed=d->antiMagicAbsorbPct?
            std::min({uint32_t(uint64_t(damage)*shellPct/100),a.absorbRemaining,
                      uint32_t(uint64_t(p.maxHealth)*d->antiMagicHealthPct/100)}):
            std::min(damage,a.absorbRemaining);
        // spell_gen_absorb0_hitlimit1::Absorb: absorbAmount = min(limit, absorbAmount).
        if(d->absorbHitLimit)absorbed=std::min(absorbed,d->absorbHitLimit);
        // Frost Warding: the mage's Fire or Frost Ward takes the whole hit unspent and 57776 gives that much mana;
        // Incanter's Absorption still counts the hit.
        if(absorbed&&d->wardProfile&&d->spellFamily==3&&wardingRoll<100&&wardingRoll<localFrostWardingChance(p,c)) {
            if(p.resourceType==LocalResourceType::Mana&&p.maxMana)p.mana=uint32_t(std::min<uint64_t>(p.maxMana,uint64_t(p.mana)+damage));
            p.mageAbsorbedTransient+=damage;damage=0;wardingRoll=100;continue;
        }
        if(d->manaPerAbsorbMilli && absorbed) {
            if(p.resourceType!=LocalResourceType::Mana)continue;
            // The reference truncates mana cost per hit, then proportionally
            // reduces absorption when the available mana cannot pay that cost.
            // SpellEffectInfo::CalcValueMultiplier: the owner's SPELLMOD_VALUE_MULTIPLIER (Arcane Shielding).
            const int32_t valuePct=std::max(-100,localTalentCastModifier(p,c,*d,27,true));
            const auto cost=uint32_t(uint64_t(absorbed)*d->manaPerAbsorbMilli*uint64_t(100+valuePct)/100000);
            const auto spent=std::min(cost,p.mana);
            absorbed=cost?uint32_t(uint64_t(absorbed)*spent/cost):0;
            p.mana-=spent;
        }
        damage-=absorbed;a.absorbRemaining-=absorbed;
        if(d->scriptedAbsorb==1&&d->spellFamily==6)p.shieldAbsorbedTransient+=absorbed; // 4.732 Power Word: Shield
        if(d->spellFamily==3&&(d->wardProfile||d->scriptedAbsorb==2||d->manaPerAbsorbMilli))p.mageAbsorbedTransient+=absorbed; // 4.733
        // spell_dk_anti_magic_shell_self::Trigger: 20% of absorbed damage is
        // passed to 49088 in internal power tenths, not displayed units.
        if(d->antiMagicAbsorbPct&&!d->antiMagicZoneAbsorb&&absorbed&&p.resourceType==LocalResourceType::RunicPower)
            localAddRunicPower(p,uint64_t(absorbed)*20/100);
        if(!a.absorbRemaining) {
            a.remainingMs=0;
            if(d->scriptedAbsorb==2&&d->spellFamily==3&&(d->spellFamilyFlags[1]&1u)&&(a.casterGuid?a.casterGuid:p.guid)==p.guid)p.iceBarrierBrokenTransient=true; // 4.734
            if(d->scriptedAbsorb==1&&d->spellFamily==6&&(d->spellFamilyFlags[0]&1u))p.shieldBrokenCasterTransient=a.casterGuid?a.casterGuid:p.guid; // 4.735
        }
    }
    // spell_pri_guardian_spirit::Absorb: damage that reaches the health
    // is absorbed whole, the aura removed (no +40 % on its own heal) and 48153
    // heals the pct of the maximum health, triggered.
    if(damage&&damage>=p.health)for(auto& a:p.statAuras) {
        if(!a.remainingMs||a.mapId!=p.mapId||a.instanceId!=p.instanceId)continue;
        const auto* d=c.spell(a.spellId);
        if(!d||!d->unsupportedReason.empty()||!d->guardianSpiritPct)continue;
        a.remainingMs=0;damage=0;
        uint64_t heal=localPlayerHealingTaken(p,c,uint32_t(uint64_t(p.maxHealth)*d->guardianSpiritPct/100));
        if(healThrough)heal=healThrough(p,heal); // 4.1509 Unit::HealBySpell -> CalcHealAbsorb
        p.health=uint32_t(std::min(uint64_t(p.maxHealth),uint64_t(p.health)+heal));
        break;
    }
    std::erase_if(p.statAuras,[](const auto& a){return !a.remainingMs;});
    return damage;
}
// Unit::RewardRage (Unit.cpp:16060-16090): the rage conversion of the
// unit's level (linearly adjusted above 70); an attacker's rage from damage
// dealt - (damage / conversion x 7.5 + weaponSpeedHitFactor) / 2, at most
// twice the damage term - or a victim's damage / conversion x 2.5, x3 while
// Berserker Rage (18499) holds; RATE_POWER_RAGE_INCOME 1; ModifyPower of
// uint32(rage x 10) tenths, capped at the maximum. This realm keeps whole
// points: the tenths below one ride `rageTenths`.
// an attacker's AddPct of SPELL_AURA_MOD_RAGE_FROM_DAMAGE_DEALT (Endless Rage) is `rageFromDamagePct`.
inline void localRewardRage(LocalRealmPlayer& p,uint32_t damage,uint32_t weaponSpeedHitFactor,bool attacker,int32_t rageFromDamagePct=0) {
    if(p.resourceType!=LocalResourceType::Rage||!p.maxMana||p.dead)return;
    const float level=float(p.level);
    float conversion=0.0091107836f*level*level+3.225598133f*level+4.2652911f;
    if(p.level>70)conversion+=13.27f*(level-70.f);
    float rage=0.f;
    if(attacker) {
        const float dealt=float(damage)/conversion*7.5f;
        rage=std::min((dealt+float(weaponSpeedHitFactor))/2.f,dealt*2.f);
        if(rageFromDamagePct)rage+=rage*float(rageFromDamagePct)/100.f;
    } else {
        rage=float(damage)/conversion*2.5f;
        if(std::any_of(p.statAuras.begin(),p.statAuras.end(),[](const LocalStatAura& a){return a.spellId==18499&&a.remainingMs;}))rage*=3.f;
    }
    if(!std::isfinite(rage)||rage<=0.f)return;
    const uint64_t tenths=uint64_t(uint32_t(std::min(rage*10.f,1.0e6f)))+p.rageTenths;
    p.mana=uint32_t(std::min<uint64_t>(p.maxMana,uint64_t(p.mana)+tenths/10));
    p.rageTenths=p.mana>=p.maxMana?0:uint8_t(tenths%10);
}
}
#include "game/local_talents.hpp"
