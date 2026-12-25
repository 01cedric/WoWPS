#pragma once
#include "game/local_melee.hpp"
#include "game/local_forms.hpp"
#include "game/local_talents.hpp"
#include "game/local_progression_modifiers.hpp"
#include "game/local_reactive_talents.hpp"
#include "game/local_spell_equipment.hpp"
#include "game/local_stat_auras.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace wowee::game {
namespace local_ranged_detail {
struct Item {uint32_t id;int32_t attackPower,hit,haste,spellHit;};
inline constexpr Item items[]={
#include "game/local_ranged_items_generated.inc"
};
struct Ammo {uint32_t id,subclass;float dps;uint32_t level;};
inline constexpr Ammo ammo[]={
#include "game/local_ranged_ammo_generated.inc"
};
struct Ratio {uint8_t clazz,level;float hit,haste,spellHit;};
inline constexpr Ratio ratios[]={
#include "game/local_ranged_ratios_generated.inc"
};
template<class T,size_t N> const T* find(const T(&rows)[N],uint32_t id) {
    const auto it=std::lower_bound(std::begin(rows),std::end(rows),id,[](const T& a,uint32_t b){return a.id<b;});
    return it!=std::end(rows)&&it->id==id?it:nullptr;
}
inline const LocalMeleeItem* worn(const LocalRealmPlayer& p,const LocalWorldContent& c,size_t slot) {
    const auto id=p.equipment[slot];const auto* d=c.item(id);const auto* item=localMeleeItem(id);
    if(!d||!item||item->scaling||!localEquipmentFits(d->inventoryType,d->slot,slot))return nullptr;
    uint64_t copies=0;for(const auto& s:p.inventory)if(s.itemId==id)copies+=s.count;
    if(uint64_t(std::count(p.equipment.begin(),p.equipment.begin()+slot+1,id))>copies)return nullptr;
    return item;
}
}
/// Unit::m_modSpellHitChance, StatSystem.cpp:885-886: the total of
/// SPELL_AURA_MOD_SPELL_HIT_CHANCE (55) and GetRatingBonusValue(CR_HIT_SPELL).
/// The rating half is the same `spellHit` item column and the same class/level
/// `Ratio` row the wand shot has summed since the implementation (2,520 of 5,650 items carry
/// one; 800 ratio rows); previously the cast roll read neither, and
/// WorldObject::MagicSpellHitResult adds it to every magic hit
/// (Object.cpp:3606-3615). Aura 55 has zero accepted producers (13 castable
/// rows, none imported; audit D12), so the aura half is a documented zero
/// rather than an invented container.
inline float localSpellHitRatingPercent(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(p.classId<1||p.classId>11||!p.level||p.level>80)return 0;
    const uint32_t key=uint32_t(p.classId)*100+p.level;
    const auto ratio=std::lower_bound(std::begin(local_ranged_detail::ratios),std::end(local_ranged_detail::ratios),key,
        [](const auto& a,uint32_t b){return uint32_t(a.clazz)*100+a.level<b;});
    if(ratio==std::end(local_ranged_detail::ratios)||uint32_t(ratio->clazz)*100+ratio->level!=key)return 0;
    int64_t spellHitRating=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=local_ranged_detail::worn(p,c,slot))
        if(const auto* bonus=local_ranged_detail::find(local_ranged_detail::items,item->id))spellHitRating+=bonus->spellHit;
    spellHitRating+=localTimedRating(p,c,7); // 4.139 CR_HIT_SPELL
    if(spellHitRating<=0)return 0;
    return std::clamp(float(spellHitRating)*ratio->spellHit,0.f,100.f);
}
struct LocalRangedAmounts {
    bool active=false;
    uint32_t ammoId=0,schoolMask=1,basePeriodMs=0,periodMs=0;
    float low=0,high=0,hit=0,crit=0;
};
inline bool localRangedAutoSpell(const LocalSpellDefinition& d) {
    return d.clientSpell&&((d.id==75&&d.rangedAutoProfile==1)||(d.id==5019&&d.rangedAutoProfile==2));
}
/// 3.42 GetTotalAttackPowerValue(RANGED_ATTACK) of a character: agility - 10,
/// the class's level term and the equipment's ranged attack power (the value
/// localRangedAmounts reads).
inline float localRangedAttackPower(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    const auto stats=localMeleeStats(p,c);if(!stats.sourceStats||p.level>80||!p.level||p.classId<1||p.classId>11)return 0;
    int64_t itemAp=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=local_ranged_detail::worn(p,c,slot))
        if(const auto* bonus=local_ranged_detail::find(local_ranged_detail::items,item->id))itemAp+=bonus->attackPower;
    const auto level=uint32_t(p.level);
    const float baseAp=float(stats.attributes[1])-10.f+float(p.classId==3?2*level:(p.classId==1||p.classId==4)?level:0);
    // a timed buff's MOD_RANGED_ATTACK_POWER (TOTAL_VALUE).
    const auto buffs=localTimedBuffTotals(p,c);
    // a talent's MOD_RANGED_ATTACK_POWER_OF_STAT_PERCENT: int32(GetStat(MiscValue) x amount / 100) into the mods (Careful Aim).
    int64_t statAp=0;
    if(!p.dead&&validLocalTalents(p))for(auto [id,rank]:p.talents)
        if(const auto* d=localTalentSpell(c,id,rank);d&&d->passive&&d->unsupportedReason.empty()&&d->passiveRangedApStatPct&&
           (d->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*d))
            statAp+=int64_t(float(std::max(0,stats.attributes[std::min<uint8_t>(d->passiveRangedApStat,4)]))*float(d->passiveRangedApStatPct)/100.f);
    // a timed buff's MOD_RANGED_ATTACK_POWER_OF_STAT_PERCENT (Expose Weakness: agility).
    if(!p.dead)for(const auto& a:p.statAuras)if(a.remainingMs&&a.mapId==p.mapId&&a.instanceId==p.instanceId)
        if(const auto* d=c.spell(a.spellId);d&&d->unsupportedReason.empty()&&!d->passive&&d->buffRangedApStatPct)
            statAp+=int64_t(float(std::max(0,stats.attributes[std::min<uint8_t>(d->buffApStat,4)]))*float(d->buffRangedApStatPct)/100.f);
    const double total=std::clamp(double(baseAp)+itemAp+double(localItemEnchantTotals(p,c).rangedAttackPower)+double(buffs.rangedAttackPower)+double(statAp),0.0,1000000.0);
    // Unit::GetTotalAttackPowerValue(RANGED_ATTACK): MOD_RANGED_ATTACK_POWER_PCT's TOTAL_PCT.
    return float(buffs.rangedAttackPowerMultiplier!=1.f?std::clamp(std::trunc(total*double(buffs.rangedAttackPowerMultiplier)),0.0,1000000.0):total);
}
/// 3.44 SpellInfo::IsRangedWeaponSpell: a hunter family spell (not Explosive
/// Shot's 53352 child), one whose EquippedItemSubClassMask names a bow, gun,
/// crossbow or thrown weapon, or a USES_RANGED_SLOT spell.
inline bool localRangedWeaponSpell(const LocalSpellDefinition& d) {
    return (d.spellFamily==9&&!(d.spellFamilyFlags[1]&0x10000000u))||(d.requiredItemSubclasses&0x5000Cu)||d.sourceUsesRangedSlot;
}
/// 3.44 Spell::Spell's m_attackType == RANGED_ATTACK: a RANGED class spell
/// that is a ranged weapon spell (Hammer of Wrath is RANGED class and still
/// BASE_ATTACK), or an auto-repeat one (the wand).
inline bool localSpellRangedAttackType(const LocalSpellDefinition& d) {
    return d.sourceDamageClass==3?localRangedWeaponSpell(d):d.sourceDamageClass!=2&&d.rangedAutoProfile!=0;
}
/// 3.44 Unit::m_modRangedHitChance of a character: the equipment's ranged hit
/// rating (ITEM_MOD_HIT_RANGED_RATING and ITEM_MOD_HIT_RATING through
/// CR_HIT_RANGED, the `hit` column the Auto Shot reads) and the aura-54
/// talents. Unit::MeleeSpellMissChance subtracts it for a RANGED class spell.
inline float localRangedHitChance(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    const auto stats=localMeleeStats(p,c);if(!stats.sourceStats||p.level>80||!p.level||p.classId<1||p.classId>11)return 0;
    const uint32_t key=p.classId*100+p.level;
    const auto ratio=std::lower_bound(std::begin(local_ranged_detail::ratios),std::end(local_ranged_detail::ratios),key,
        [](const auto& a,uint32_t b){return uint32_t(a.clazz)*100+a.level<b;});
    if(ratio==std::end(local_ranged_detail::ratios)||uint32_t(ratio->clazz)*100+ratio->level!=key)return 0;
    int64_t hitRating=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=local_ranged_detail::worn(p,c,slot))
        if(const auto* bonus=local_ranged_detail::find(local_ranged_detail::items,item->id))hitRating+=bonus->hit;
    hitRating+=localTimedRating(p,c,6); // 4.139 CR_HIT_RANGED
    return std::clamp(float(hitRating)*ratio->hit+stats.talentWeaponHitPct,0.f,100.f);
}
/// 3.44 Spell::TakeAmmo for a character's spell of m_attackType RANGED_ATTACK
/// that deals damage (Spell::HandleLaunchPhase: CU_DIRECT_DAMAGE, once per
/// target): a bow, crossbow or gun spends one of the ammunition PLAYER_AMMO_ID
/// names - here, as for the Auto Shot, the first compatible owned stack the
/// character's level allows - and a stackable thrown weapon one of itself.
/// A wand, no or no usable ranged weapon, no ammunition and a single thrown
/// weapon (whose durability the reference wears instead) spend nothing:
/// SCHOOL_DAMAGE has no SPELL_FAILED_NO_AMMO check (Spell::CheckItems).
inline uint32_t localSpellAmmoToTake(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    const auto* weapon=local_ranged_detail::worn(p,c,17);
    if(!weapon||weapon->itemClass!=2)return 0;
    if(weapon->subclass==2||weapon->subclass==3||weapon->subclass==18) {
        const uint32_t subclass=weapon->subclass==3?3:2;
        for(const auto& s:p.inventory)if(s.count&&c.item(s.itemId)) {
            const auto* ammo=local_ranged_detail::find(local_ranged_detail::ammo,s.itemId);
            if(ammo&&ammo->subclass==subclass&&p.level>=ammo->level)return ammo->id;
        }
        return 0;
    }
    const auto* item=c.item(weapon->id);
    return weapon->subclass==16&&item&&item->stack>1?weapon->id:0;
}
/// 3.60 CR_HASTE_RANGED of the worn items at the class and level's combat
/// rating: Unit::m_modAttackSpeedPct[RANGED_ATTACK] is 1 / (1 + this / 100)
/// (localRangedAmounts' period reads the same).
inline float localRangedHasteRatingPct(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(p.classId<1||p.classId>11||!p.level||p.level>80)return 0;
    const uint32_t key=p.classId*100+p.level;
    const auto ratio=std::lower_bound(std::begin(local_ranged_detail::ratios),std::end(local_ranged_detail::ratios),key,
        [](const auto& a,uint32_t b){return uint32_t(a.clazz)*100+a.level<b;});
    if(ratio==std::end(local_ranged_detail::ratios)||uint32_t(ratio->clazz)*100+ratio->level!=key)return 0;
    int64_t hasteRating=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=local_ranged_detail::worn(p,c,slot))
        if(const auto* bonus=local_ranged_detail::find(local_ranged_detail::items,item->id))hasteRating+=bonus->haste;
    hasteRating+=localTimedRating(p,c,18); // 4.139 CR_HASTE_RANGED
    return std::clamp(float(hasteRating)*ratio->haste,0.f,1000.f);
}
/// 4.636 the learned talents' SPELL_AURA_MOD_RANGED_HASTE (Serpent's Swiftness): ApplyAttackTimePercentMod
/// per aura, the factor 100 / (100 + x) on the ranged attack time.
/// 4.1362 a creature's MOD_MELEE_RANGED_HASTE_2 on the character (harmfulAuras with hasteRanged):
/// ApplyAttackTimePercentMod(RANGED_ATTACK) - a positive amount divides the time, a negative one multiplies it.
inline float localViewRangedSpeed(const LocalRealmPlayer& p) {
    int32_t haste=0;
    for(const auto& a:p.harmfulAuras)if(a.hasteRanged&&a.remainingMs)haste+=a.hastePct;
    haste=std::clamp(haste,-1000,1000);
    return haste>0?100.f/float(100+haste):haste<0?float(100-haste)/100.f:1.f;
}
inline float localTalentRangedSpeed(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    if(p.dead || p.classId<1 || p.classId>11 || !validLocalTalents(p))return localViewRangedSpeed(p);
    float factor=localViewRangedSpeed(p); // 4.1362
    for(auto [id,rank]:p.talents)if(const auto* s=localTalentSpell(c,id,rank);s&&s->passive&&s->unsupportedReason.empty()&&s->passiveRangedHastePct&&
        (s->allowableClasses&(1u<<(p.classId-1)))&&localTalentPrerequisitesReady(p,c,*s))factor*=100.f/float(100+s->passiveRangedHastePct);
    return factor;
}
/// 3.60 Unit::resetAttackTimer(RANGED_ATTACK): the ranged weapon's delay at
/// the ranged haste (a bow, gun, crossbow, wand or thrown weapon); 0 without one.
/// 3.61 with the SPELL_AURA_MOD_RANGED_HASTE auras (Rapid Fire) too.
inline uint32_t localRangedPeriodMs(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    const auto* weapon=local_ranged_detail::worn(p,c,17);
    if(!weapon||weapon->itemClass!=2||!weapon->delay||weapon->delay>60000||
       (weapon->subclass!=2&&weapon->subclass!=3&&weapon->subclass!=16&&weapon->subclass!=18&&weapon->subclass!=19))return 0;
    return uint32_t(std::clamp(weapon->delay/(1.f+localRangedHasteRatingPct(p,c)/100.f)*localTimedBuffTotals(p,c).rangedSpeed*localTalentRangedSpeed(p,c),1.f,60000.f));
}
/// 3.60 Unit::ModSpellCastTime for DmgClass RANGED: the cast time times
/// m_modAttackSpeedPct[RANGED_ATTACK] (100 / (100 + the ranged haste)).
/// 3.61 and the ranged haste auras' factors.
inline uint32_t localRangedHastedCastTime(const LocalRealmPlayer& p,const LocalWorldContent& c,uint32_t castTimeMs) {
    return uint32_t(std::clamp<int64_t>(int64_t(float(castTimeMs)*(100.f/(100.f+localRangedHasteRatingPct(p,c)))*localTimedBuffTotals(p,c).rangedSpeed*localTalentRangedSpeed(p,c)),0,600000));
}
/// 3.61 Unit::ApplyAttackTimePercentMod(RANGED_ATTACK): when the ranged
/// period changes (a ranged haste aura comes or goes), the running ranged
/// timer keeps its fraction of the period (remainingTimePct).
inline void localRescaleRangedTimer(LocalRealmPlayer& p,const LocalWorldContent& c) {
    const auto period=localRangedPeriodMs(p,c);
    if(period&&p.rangedPeriodMs&&period!=p.rangedPeriodMs&&p.rangedRemainingMs)
        p.rangedRemainingMs=uint32_t(std::clamp<double>(double(p.rangedRemainingMs)*period/p.rangedPeriodMs,1,600000));
    p.rangedPeriodMs=period;
}
/// 3.60 Spell::EffectSchoolDMG's hunter arm for Steady Shot (a player): the
/// ranged weapon's two damage entries summed as the item has them
/// (GetWeaponDamageRange), irand over their truncated bounds - the minimum
/// alone when the maximum is 0 and below it - and the ammunition's DPS times
/// the unhasted attack time (GetAmmoDPS x GetAttackTime x 0.001).
struct LocalSteadyShotWeapon { bool active=false; int32_t low=0,high=0,ammo=0; };
inline LocalSteadyShotWeapon localSteadyShotWeapon(const LocalRealmPlayer& p,const LocalWorldContent& c) {
    LocalSteadyShotWeapon w;
    const auto* weapon=local_ranged_detail::worn(p,c,17);
    if(!weapon||weapon->itemClass!=2||!weapon->delay||weapon->delay>60000)return w;
    const float low=weapon->damage[0]+weapon->damage[2],high=weapon->damage[1]+weapon->damage[3];
    if(high==0.f&&low>high){w.low=w.high=int32_t(low);}
    else {w.low=int32_t(low);w.high=int32_t(high);if(w.low>w.high)std::swap(w.low,w.high);}
    if(weapon->subclass==2||weapon->subclass==3||weapon->subclass==18) {
        const uint32_t subclass=weapon->subclass==3?3:2;
        for(const auto& s:p.inventory)if(s.count&&c.item(s.itemId)) {
            const auto* ammo=local_ranged_detail::find(local_ranged_detail::ammo,s.itemId);
            if(ammo&&ammo->subclass==subclass&&p.level>=ammo->level){w.ammo=int32_t(ammo->dps*float(weapon->delay)*.001f);break;}
        }
    }
    w.active=true;return w;
}
/// 3.59 Player::CalculateMinMaxDamage(RANGED_ATTACK, normalized, true) for a
/// ranged weapon strike (Unit::CalculateDamage): the weapon's primary damage
/// with the ranged attack power over 14 and the ammunition's DPS, both times
/// Unit::GetAPMultiplier (the weapon's unhasted delay, or 2.8 s normalized for
/// a bow, gun or crossbow), times the physical, timed and weapon talent
/// factors (the Auto Shot's own); a normalized strike adds the weapon's second
/// damage entry as the item has it. Inactive without a bow, gun or crossbow
/// and a compatible ammunition stack (Spell::CheckItems' SPELL_FAILED_NO_AMMO
/// for a weapon damage effect of RANGED_ATTACK).
struct LocalRangedWeaponRange { bool active=false; float low=0,high=0,totalPct=1,apMultiplier=0; uint32_t ammoId=0; };
inline LocalRangedWeaponRange localRangedWeaponRange(const LocalRealmPlayer& p,const LocalWorldContent& c,bool normalized) {
    LocalRangedWeaponRange r;
    if(p.classId<1||p.classId>11||p.dead||!p.health)return r;
    const auto* weapon=local_ranged_detail::worn(p,c,17);
    if(!weapon||weapon->itemClass!=2||!weapon->delay||weapon->delay>60000||weapon->school[0]!=0||
       weapon->damage[0]>weapon->damage[1]||weapon->damage[2]>weapon->damage[3]||
       (weapon->subclass!=2&&weapon->subclass!=3&&weapon->subclass!=18))return r;
    const uint32_t subclass=weapon->subclass==3?3:2;float ammoDps=0;
    for(const auto& s:p.inventory)if(s.count&&c.item(s.itemId)) {
        const auto* ammo=local_ranged_detail::find(local_ranged_detail::ammo,s.itemId);
        if(ammo&&ammo->subclass==subclass&&p.level>=ammo->level){r.ammoId=ammo->id;ammoDps=ammo->dps;break;}
    }
    if(!r.ammoId)return r;
    const float ap=localRangedAttackPower(p,c);
    r.apMultiplier=normalized?2.8f:float(weapon->delay)/1000.f;
    const float bonus=ap/14.f*r.apMultiplier+ammoDps*r.apMultiplier;
    r.totalPct=localTalentPhysicalDamageMultiplier(p,c)*localTimedDamageMultiplier(p,c,false)*
        localTalentWeaponDamageMultiplier(p,c,weapon->itemClass,weapon->subclass,weapon->inventoryType);
    // a scope's ITEM_ENCHANTMENT_TYPE_DAMAGE: UNIT_MOD_DAMAGE_RANGED TOTAL_VALUE, before TOTAL_PCT.
    const float scope=float(localItemEnchantTotals(p,c).rangedDamage);
    r.low=std::max(0.f,weapon->damage[0]+bonus+scope)*r.totalPct;r.high=std::max(0.f,weapon->damage[1]+bonus+scope)*r.totalPct;
    if(normalized){r.low+=weapon->damage[2];r.high+=weapon->damage[3];}
    r.active=true;return r;
}
inline LocalRangedAmounts localRangedAmounts(const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& d) {
    LocalRangedAmounts a;
    if(!localRangedAutoSpell(d)||p.classId<1||p.classId>11||
       (d.allowableClasses&&!(d.allowableClasses&(1u<<(p.classId-1))))||p.dead||!p.health||p.flight.active||p.transportEntry||p.mountSpellId||
       !localSpellEquipmentReady(p,c,d)||!localFormEnvironmentReady(p,d))return a;
    const auto* form=localActiveForm(p);
    if(form&&(form->form==1||form->form==5||form->form==8||form->form==16))return a;
    const auto* weapon=local_ranged_detail::worn(p,c,17);
    if(!weapon||weapon->itemClass!=2||!weapon->delay||weapon->delay>60000||weapon->school[0]>6||
       weapon->damage[0]>weapon->damage[1]||weapon->damage[2]||weapon->damage[3])return a;
    const bool wand=d.rangedAutoProfile==2;
    if(wand?weapon->subclass!=19:(weapon->subclass!=2&&weapon->subclass!=3&&weapon->subclass!=18))return a;
    float ammoDps=0;
    if(!wand) {
        const uint32_t subclass=weapon->subclass==3?3:2;
        // Local inventory selection: first compatible owned stack. Damage and
        // consumption always use that exact source projectile, never free ammo.
        for(const auto& s:p.inventory)if(s.count&&c.item(s.itemId)) {
            const auto* ammo=local_ranged_detail::find(local_ranged_detail::ammo,s.itemId);
            if(ammo&&ammo->subclass==subclass&&p.level>=ammo->level){a.ammoId=ammo->id;ammoDps=ammo->dps;break;}
        }
        if(!a.ammoId)return a;
    }
    const auto stats=localMeleeStats(p,c);if(!stats.sourceStats||p.level>80||!p.level)return a;
    const uint32_t key=p.classId*100+p.level;
    const auto ratio=std::lower_bound(std::begin(local_ranged_detail::ratios),std::end(local_ranged_detail::ratios),key,
        [](const auto& a,uint32_t b){return uint32_t(a.clazz)*100+a.level<b;});
    if(ratio==std::end(local_ranged_detail::ratios)||uint32_t(ratio->clazz)*100+ratio->level!=key)return a;
    int64_t itemAp=0,hitRating=0,hasteRating=0,spellHitRating=0;
    for(size_t slot=0;slot<p.equipment.size();++slot)if(const auto* item=local_ranged_detail::worn(p,c,slot))
        if(const auto* bonus=local_ranged_detail::find(local_ranged_detail::items,item->id)){
            itemAp+=bonus->attackPower;hitRating+=bonus->hit;hasteRating+=bonus->haste;spellHitRating+=bonus->spellHit;
        }
    hitRating+=localTimedRating(p,c,6);hasteRating+=localTimedRating(p,c,18);spellHitRating+=localTimedRating(p,c,7); // 4.139
    const auto level=uint32_t(p.level);
    const float baseAp=float(stats.attributes[1])-10.f+float(p.classId==3?2*level:(p.classId==1||p.classId==4)?level:0);
    const auto ap=std::clamp(double(baseAp)+itemAp+double(localItemEnchantTotals(p,c).rangedAttackPower)+double(localTimedBuffTotals(p,c).rangedAttackPower),0.0,1000000.0);
    a.basePeriodMs=weapon->delay;
    const float haste=std::clamp(float(hasteRating)*ratio->haste,0.f,1000.f);
    a.periodMs=uint32_t(std::clamp(weapon->delay/(1.f+haste/100.f)*localTimedBuffTotals(p,c).rangedSpeed*localTalentRangedSpeed(p,c),1.f,60000.f)); // 3.61 Rapid Fire
    a.schoolMask=wand?1u<<weapon->school[0]:d.schoolMask;
    const float seconds=weapon->delay/1000.f;
    const float bonus=float(ap/14)*seconds+ammoDps*seconds;
    const float scope=wand?0.f:float(localItemEnchantTotals(p,c).rangedDamage); // 4.977
    a.low=std::max(0.f,weapon->damage[0]+bonus+scope);a.high=std::max(0.f,weapon->damage[1]+bonus+scope);
    if(a.schoolMask&1) {
        const float factor=localTalentPhysicalDamageMultiplier(p,c)*localTimedDamageMultiplier(p,c,false)*
            localTalentWeaponDamageMultiplier(p,c,weapon->itemClass,weapon->subclass,weapon->inventoryType);
        a.low*=factor;a.high*=factor;
    }
    a.hit=wand?std::clamp(float(spellHitRating)*ratio->spellHit,0.f,100.f):
        std::clamp(float(hitRating)*ratio->hit+stats.talentWeaponHitPct,0.f,100.f);
    a.crit=d.sourceCantCrit?0:wand?localSpellCritChance(p,c,a.schoolMask):localRangedCritChance(p,c);
    a.active=true;return a;
}
inline void localStopRangedAuto(LocalRealmPlayer& p) {
    p.rangedAutoSpellId=0;p.rangedTarget=0;p.rangedWeapon=0;
    // Preserve ranged recovery, as StopAttack does not reset GetAttackTime.
}
inline bool localRangedPositionChanged(const LocalRealmPlayer& p) {
    const auto dx=p.x-p.rangedOriginX,dy=p.y-p.rangedOriginY,dz=p.z-p.rangedOriginZ;
    return dx*dx+dy*dy+dz*dz>.0001f;
}
inline void localRangedRememberPosition(LocalRealmPlayer& p) {
    p.rangedOriginX=p.x;p.rangedOriginY=p.y;p.rangedOriginZ=p.z;p.rangedOriginRevision=p.positionRevision;
}
/// 3.24 deflect: SPELL_AURA_DEFLECT_SPELLS' chance x 100 when the attack comes
/// from the creature's front and it is not stunned (Unit::MeleeSpellHitResult:
/// a ranged attack can only miss, resist and deflect - the deflection rides
/// the same roll after the miss). A wand's Shoot takes the magic table.
/// 3.44 Unit::MeleeSpellHitResult and the critical roll of a character's
/// RANGED class spell against a creature (Arcane Shot, Hammer of Wrath). The
/// damage class makes the attack RANGED_ATTACK: a miss of
/// MeleeSpellMissChance (5 % and the skill term against the creature's level
/// for its target, less m_modRangedHitChance, 0..60 %; none for
/// SPELL_ATTR7_NO_ATTACK_MISS), then - unless SPELL_ATTR0_NO_ACTIVE_DEFENSE -
/// `deflect` (the creature's deflection from its front, 0..10000) on the
/// same roll; it is never dodged, parried or blocked. ALWAYS_HIT skips that
/// roll. The critical chance is SpellDoneCritChance's for m_attackType (the
/// ranged one for a ranged weapon spell, the melee one otherwise) with
/// SpellTakenCritChance's 0.04 % per point of the creature's defense above
/// the caster's skill; a spell without direct damage cannot crit. hitRoll is
/// urand(0, 10000), critRoll 0..9999.
inline LocalMeleeOutcome localRollRangedSpell(const LocalRealmPlayer& p,const LocalRealmNpc& n,const LocalWorldContent& c,
                                              const LocalSpellDefinition& d,uint32_t hitRoll,uint32_t critRoll,uint32_t deflect) {
    const int diff=(int(localNpcLevelForTarget(n,p.level))-int(p.level))*5;
    if(!d.sourceAlwaysHit) {
        // less the victim's MOD_ATTACKER_RANGED_HIT_CHANCE (Unit::MeleeSpellMissChance).
        const float miss=d.sourceNoAttackMiss?0.f:std::clamp(5.f+(diff>10?1.f+(diff-10)*.4f:diff*.1f)-localRangedHitChance(p,c)-
                                                             float(localNpcBuffTotal(n,&LocalNpcBuff::attackerRangedHitPct)),0.f,60.f);
        const auto missChance=uint32_t(miss*100.f);
        if(hitRoll<missChance)return LocalMeleeOutcome::Miss;
        if(!d.sourceNoActiveDefense&&deflect&&hitRoll<missChance+deflect)return LocalMeleeOutcome::Deflect;
    }
    if(d.sourceCantCrit||!d.damage)return LocalMeleeOutcome::Hit;
    const float done=(localSpellRangedAttackType(d)?localRangedCritChance(p,c):localMeleeStats(p,c).crit)+float(localTalentCastModifier(p,c,d,7,false)); // 4.75
    const float crit=std::clamp(done-float(diff)*.04f+float(n.attackerCritPct)+localNpcCritForCaster(n,p.guid),0.f,100.f);
    return float(critRoll)<crit*100.f?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit;
}
inline LocalMeleeOutcome localRollRanged(const LocalRealmPlayer& p,const LocalRealmNpc& n,
                                      const LocalRangedAmounts& a,uint32_t missRoll,uint32_t critRoll,bool wand=false,uint32_t deflect=0) {
    const int diff=(int(n.level)-int(p.level))*5;
    const int levelDiff=int(n.level)-int(p.level);
    const float miss=wand?std::clamp((levelDiff<3?4.f+levelDiff:6.f+(levelDiff-2)*11.f)-a.hit,0.f,99.f):
        std::clamp(5.f+(diff>10?1.f+(diff-10)*.4f:diff*.1f)-a.hit-float(localNpcBuffTotal(n,&LocalNpcBuff::attackerRangedHitPct)),0.f,60.f); // 4.1382
    if((wand?missRoll+1:missRoll)<miss*100)return LocalMeleeOutcome::Miss;
    if(!wand&&deflect&&missRoll<miss*100+float(deflect))return LocalMeleeOutcome::Deflect;
    const float crit=std::clamp(a.crit-(wand?0.f:diff*.04f)+float(n.attackerCritPct)+localNpcCritForCaster(n,p.guid),0.f,100.f);
    return critRoll<crit*100?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit;
}
}
