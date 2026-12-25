#pragma once
#include "game/local_melee.hpp"
#include "game/local_combat_reach.hpp"
#include <algorithm>
#include <cmath>
namespace wowee::game {
// Authority-computed modifiers, never imported from owner/client status. The
// live producer must supply equipment/auras/resilience; a pure roll test does
// not establish their original-data import or gameplay integration.
struct LocalHumanMeleeModifiers {
    float weaponSkillBonus=0,critChanceReduction=0,dodgeBonus=0,dodgeMultiplier=1;
    bool ignoreDirection=false,victimControlled=false;
};
// Pinned Unit.cpp RollMeleeOutcomeAgainst/GetWeaponSkillValue/GetDefenseSkillValue
// and MeleeSpellMissChance (4e80596): PvP uses maximum weapon/defense skills,
// actual player avoidance and expertise. Humans never glance or crush humans.
inline LocalMeleeOutcome localRollHumanMelee(const LocalRealmPlayer& attacker,const LocalRealmPlayer& victim,
        const LocalMeleeStats& a,const LocalMeleeStats& v,uint32_t roll,bool offHand=false,
        bool nextSwingQueued=false,LocalHumanMeleeModifiers mod={}) {
    if(roll>10000 || !attacker.level || !victim.level ||
       !std::isfinite(a.hit)||!std::isfinite(a.crit)||!std::isfinite(a.offHandCrit)||
       !std::isfinite(a.expertise)||!std::isfinite(v.missBonus)||!std::isfinite(v.defense)||
       !std::isfinite(v.dodge)||!std::isfinite(v.parry)||!std::isfinite(v.block)||
       !std::isfinite(v.incomingCritReductionPct)||!std::isfinite(mod.weaponSkillBonus)||
       !std::isfinite(mod.critChanceReduction)||!std::isfinite(mod.dodgeBonus)||
       !std::isfinite(mod.dodgeMultiplier)||mod.dodgeMultiplier<0)return LocalMeleeOutcome::Miss;
    const float levelDiff=float(int(victim.level)-int(attacker.level))*5.f;
    const float missDiff=levelDiff-mod.weaponSkillBonus;
    const float miss=std::clamp(5.f+v.missBonus+v.meleeMissBonus+(missDiff>0?missDiff*.04f:missDiff*.02f)+
        (a.offHand&&!nextSwingQueued?19.f:0.f)-a.hit,0.f,60.f);
    int32_t sum=0;
    const auto take=[&](float chance) {
        const int32_t units=int32_t(std::clamp(chance,0.f,100.f)*100.f);
        sum+=units;return units>0&&roll<uint32_t(sum);
    };
    if(take(miss))return LocalMeleeOutcome::Miss;
    const bool direction=mod.ignoreDirection||localHasInArcPi(victim.x,victim.y,victim.orientation,attacker.x,attacker.y);
    const bool defense=direction&&!victim.castingSpellId&&!mod.victimControlled;
    const float skillBonus=-missDiff*.04f;
    // Source only subtracts skillBonus from a positive avoidance term: a
    // low-level attacker cannot invent a parry/shield for an unarmed victim.
    const auto avoid=[&](float chance) {return defense&&chance>0?std::max(0.f,chance-skillBonus):0.f;};
    if(take(avoid((v.dodge+a.targetDodge-a.expertise+mod.dodgeBonus)*mod.dodgeMultiplier)))return LocalMeleeOutcome::Dodge;
    if(take(avoid(v.parry-a.expertise)))return LocalMeleeOutcome::Parry;
    if(take(avoid(v.block)))return LocalMeleeOutcome::Block;
    const float critical=(offHand?a.offHandCrit:a.crit)-(levelDiff+v.defense)*.04f-
        v.incomingCritReductionPct-mod.critChanceReduction;
    if(take(critical))return LocalMeleeOutcome::Critical;
    return LocalMeleeOutcome::Hit;
}
// P4 a character's MELEE / RANGED class spell at a character: Unit::MeleeSpellHitResult (Unit.cpp:3316-3485) and the
// separate critical roll of Spell::DoAllEffectOnTarget (Unit::SpellDoneCritChance + SpellTakenCritChance :9213-9415).
// hitRoll is urand(0, 10000), critRoll 0..9999. The attacker-side numbers come from the authority (melee hit/crit/
// expertise, or the ranged hit/crit for a ranged weapon spell); the victim's from its own localMeleeStats.
struct LocalHumanMeleeSpellRules {
    float hit=0,crit=0,expertise=0,targetDodge=0,weaponSkillBonus=0,critChanceReduction=0,enemyDodgeMultiplier=1,critFlat=0;
    bool ranged=false,alwaysHit=false,noMiss=false,noActiveDefense=false,noDodge=false,noParry=false,fullBlock=false;
    bool cantCrit=false,victimControlled=false,victimCasting=false,ignoreDirection=false,victimSitting=false;
};
inline LocalMeleeOutcome localRollHumanMeleeSpell(const LocalRealmPlayer& attacker,const LocalRealmPlayer& victim,
        const LocalMeleeStats& v,uint32_t hitRoll,uint32_t critRoll,const LocalHumanMeleeSpellRules& r) {
    if(hitRoll>10000||!attacker.level||!victim.level||!std::isfinite(r.hit)||!std::isfinite(r.crit)||!std::isfinite(r.expertise)||
       !std::isfinite(r.targetDodge)||!std::isfinite(r.weaponSkillBonus)||!std::isfinite(r.critChanceReduction)||!std::isfinite(r.critFlat)||
       !std::isfinite(r.enemyDodgeMultiplier)||r.enemyDodgeMultiplier<0||!std::isfinite(v.missBonus)||!std::isfinite(v.defense)||
       !std::isfinite(v.dodge)||!std::isfinite(v.parry)||!std::isfinite(v.block)||!std::isfinite(v.deflect)||
       !std::isfinite(v.incomingCritReductionPct))return LocalMeleeOutcome::Miss;
    const float levelDiff=float(int(victim.level)-int(attacker.level))*5.f;
    const float skillDiff=r.weaponSkillBonus-levelDiff; // attackerWeaponSkill - victim->GetMaxSkillValueForLevel(this)
    const auto critical=[&]{
        if(r.cantCrit)return LocalMeleeOutcome::Hit;
        // SpellTakenCritChance's MELEE arm: 100 % at a sitting / sleeping character (not the RANGED class).
        if(!r.ranged&&r.victimSitting)return LocalMeleeOutcome::Critical;
        // ApplyResilience(CR_CRIT_TAKEN_MELEE / _RANGED) and (GetMaxSkillValueForLevel - GetDefenseSkillValue) x 0.04.
        const float chance=r.crit+r.critFlat-(levelDiff+v.defense)*.04f-v.incomingCritReductionPct-r.critChanceReduction;
        return float(critRoll)<std::clamp(chance,0.f,100.f)*100.f?LocalMeleeOutcome::Critical:LocalMeleeOutcome::Hit;
    };
    if(r.alwaysHit)return critical();
    // MeleeSpellMissChance with a player victim: 0.04 per point of skill below, 0.02 above; no dual-wield term for a spell.
    const float missDiff=-skillDiff;
    const float miss=r.noMiss?0.f:std::clamp(5.f+v.missBonus+(r.ranged?v.rangedMissBonus:v.meleeMissBonus)+
        (missDiff>0?missDiff*.04f:missDiff*.02f)-r.hit,0.f,60.f);
    int64_t tmp=int64_t(miss*100.f);
    if(int64_t(hitRoll)<tmp)return LocalMeleeOutcome::Miss;
    if(r.noActiveDefense)return critical();
    const bool front=r.ignoreDirection||localHasInArcPi(victim.x,victim.y,victim.orientation,attacker.x,attacker.y);
    if(r.ranged) {
        // "Ranged attacks can only miss, resist and deflect": the deflection only from the front of a victim not stunned.
        if(!r.victimControlled&&front) {
            tmp+=int64_t(std::clamp(v.deflect,0.f,100.f)*100.f);
            if(int64_t(hitRoll)<tmp)return LocalMeleeOutcome::Deflect;
        }
        return critical();
    }
    // From behind a player victim can neither dodge (PvP), parry nor block.
    const bool canDodge=!r.noDodge&&front,canParry=!r.noParry&&front,canBlock=r.fullBlock&&front;
    const bool suppressed=r.victimCasting||r.victimControlled; // IsNonMeleeSpellCast(false, false, true) || UNIT_STATE_CONTROLLED
    if(canDodge) {
        int32_t chance=int32_t((v.dodge+r.targetDodge)*100.f)-int32_t(skillDiff*4.f);
        chance=int32_t(float(chance)*r.enemyDodgeMultiplier);chance-=int32_t(r.expertise*100.f);
        if(chance<0||suppressed)chance=0;
        tmp+=chance;if(int64_t(hitRoll)<tmp)return LocalMeleeOutcome::Dodge;
    }
    if(canParry) {
        int32_t chance=int32_t(v.parry*100.f)-int32_t(skillDiff*4.f)-int32_t(r.expertise*100.f);
        if(chance<0||suppressed)chance=0;
        tmp+=chance;if(int64_t(hitRoll)<tmp)return LocalMeleeOutcome::Parry;
    }
    if(canBlock) {
        int32_t chance=int32_t(v.block*100.f)-int32_t(skillDiff*4.f);
        if(chance<0||suppressed)chance=0;
        tmp+=chance;if(int64_t(hitRoll)<tmp)return LocalMeleeOutcome::Block;
    }
    return critical();
}
/// Unit::isSpellBlocked (Unit.cpp:3262-3286) for a physical MELEE / RANGED class spell at a character: not for NO_ACTIVE_DEFENSE
/// or ALWAYS_HIT, only from the front, GetUnitBlockChance + (weapon skill - max skill) x 0.04, none while the victim casts or is
/// controlled. roll 0..9999 (roll_chance_f).
inline bool localHumanMeleeSpellBlocked(const LocalRealmPlayer& attacker,const LocalRealmPlayer& victim,const LocalMeleeStats& v,
        uint32_t roll,const LocalHumanMeleeSpellRules& r) {
    if(r.alwaysHit||r.noActiveDefense||!std::isfinite(v.block))return false;
    if(!r.ignoreDirection&&!localHasInArcPi(victim.x,victim.y,victim.orientation,attacker.x,attacker.y))return false;
    float chance=v.block+(r.weaponSkillBonus-float(int(victim.level)-int(attacker.level))*5.f)*.04f;
    if(chance<0||r.victimCasting||r.victimControlled)chance=0;
    return float(roll)<std::min(chance,100.f)*100.f;
}
} // namespace wowee::game
