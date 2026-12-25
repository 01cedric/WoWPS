#pragma once
// Pure decisions of the shared combat rules (package 4), split out of the authority so CPU-side tests can pin
// them without linking local_gameplay.cpp. Each function is the exact rule its call site used before; the call sites
// keep the state changes.
#include <algorithm>
#include <cstdint>

namespace wowee::game {

// ---------------------------------------------------------------- the cast's reaction to damage (4.1488, 4.1496)
// Unit::DealDamage's cast block for a character victim (see playerCastTakeDamage): the damage source's
// SPELL_ATTR4_NO_PUSHBACK / channel destination skips it; with no damage left only an absorbed hit counts; a cast with
// SPELL_INTERRUPT_FLAG_ABORT_ON_DMG (0x10) is interrupted; a channel is delayed (when damage is left); a cast with
// PUSH_BACK (0x02) and without SPELL_ATTR6_NO_PUSHBACK is delayed by 500 ms less the reduction, twice at most, never past
// its original length.
struct LocalCastDamageInput {
    uint32_t damage=0;
    bool sourceNoCausePushback=false, sourceDstChannel=false, absorbed=true;
    bool channeling=false, casting=false;
    uint32_t interruptFlags=0;      // the cast's InterruptFlags
    bool castNoPushback=false;      // SPELL_ATTR6_NO_PUSHBACK
    uint8_t pushbackCount=0;
    uint32_t reductionPct=0;        // talents + procs, clamped by the caller or here
    uint32_t castTotalMs=0, castRemainingMs=0;
};
struct LocalCastDamageReaction { bool skip=false, interrupt=false, delayChannel=false; uint32_t pushbackMs=0; };
inline LocalCastDamageReaction localCastDamageReaction(const LocalCastDamageInput& in) {
    LocalCastDamageReaction r;
    if(in.damage&&(in.sourceNoCausePushback||in.sourceDstChannel)){r.skip=true;return r;}
    if(!in.damage&&!in.absorbed){r.skip=true;return r;}
    if(in.channeling){r.delayChannel=in.damage!=0;return r;}
    if(!in.casting)return r;
    if(in.interruptFlags&0x10u){r.interrupt=true;return r;}
    if(!in.damage||!(in.interruptFlags&2u)||in.castNoPushback||in.pushbackCount>=2)return r;
    const uint32_t reduction=std::min(100u,in.reductionPct);
    if(reduction>=100)return r;
    const uint32_t room=in.castTotalMs>in.castRemainingMs?in.castTotalMs-in.castRemainingMs:0u;
    r.pushbackMs=std::min(500u*(100u-reduction)/100u,room);
    return r;
}

// ---------------------------------------------------------------- the interrupt effect (4.1509)
// Spell::EffectInterruptCast: only a cast whose PreventionType is SPELL_PREVENTION_TYPE_SILENCE (1) and whose
// InterruptFlags (a generic cast) or ChannelInterruptFlags (a channel) carry SPELL_INTERRUPT_FLAG_INTERRUPT (0x8).
inline bool localCastInterruptibleByEffect(uint8_t preventionType,bool channeling,uint32_t interruptFlags,uint32_t channelInterruptFlags) {
    return preventionType==1&&((channeling?channelInterruptFlags:interruptFlags)&0x8u)!=0;
}

// ---------------------------------------------------------------- heal absorb (4.1501)
// Unit::CalcHealAbsorb: the holder's SCHOOL_HEAL_ABSORB auras whose MiscValue meets the heal's school mask take what they
// can of the heal in order, each down by what it took. Returns the heal left; `amounts[i]` reaching 0 means the aura goes.
struct LocalHealAbsorbSlot { uint32_t* amount=nullptr; uint8_t school=0; };
inline uint32_t localConsumeHealAbsorb(LocalHealAbsorbSlot* slots,size_t count,uint32_t healing,uint32_t schoolMask=127,uint32_t* absorbedOut=nullptr) {
    uint32_t absorbed=0;
    for(size_t i=0;i<count&&absorbed<healing;++i) {
        auto& s=slots[i];
        if(!s.amount||!*s.amount||!(s.school&schoolMask))continue;
        const uint32_t take=std::min(*s.amount,healing-absorbed);
        *s.amount-=take;absorbed+=take;
    }
    if(absorbedOut)*absorbedOut=absorbed;
    return healing-absorbed;
}

// ---------------------------------------------------------------- spell hit at a creature (4.1496)
// Unit::MagicSpellHitResult for a creature victim: 96 - leveldif below a difference of 3, else 94 - (leveldif - 2) x 11
// (7 against a player victim), plus the bonus, clamped to 1..100 %. Returns the miss chance in basis points.
inline uint32_t localMagicMissBasisPoints(int32_t victimLevel,int32_t casterLevel,bool victimIsPlayer,int32_t bonusPct=0) {
    const int32_t difference=victimLevel-casterLevel;
    int32_t hitPercent=difference<3?96-difference:94-(difference-2)*(victimIsPlayer?7:11);
    hitPercent+=bonusPct;
    return uint32_t(10000-std::clamp(hitPercent*100,100,10000));
}

// ---------------------------------------------------------------- healing threat split (ThreatManager)
// ThreatManager::ForwardThreatForAssistingMe: the budget split evenly over `count` creatures, the remainder to the first
// (lowest guid) ones so two peers split identically.
inline uint64_t localAssistThreatShare(uint64_t budget,size_t count,size_t index) {
    if(!count)return 0;
    return budget/count+(index<budget%count?1u:0u);
}

// ---------------------------------------------------------------- the leash (4.988, 4.1511, 4.1513)
// Creature::CanCreatureAttack's open-world leash: the creature may fight while GetLastLeashExtensionTime() +
// GetLeashTimer() lies ahead (or a taunt holds, or it is a world boss), else only within CreatureLeashRadius (30 yd 2D)
// of home. The extension is renewed by:
//  - the engagement (JustEngagedWith -> UpdateLeashExtensionTime);
//  - direct damage taken that is no damage shield (Unit::DealDamage; done by the caller through `extend`);
//  - ChaseMovementGenerator::DoUpdate standing in melee range of the victim: i_leashExtensionTimer starts at 5000 ms,
//    ticks only while in range (it is reset to BASE_ATTACK while out of range and travelling), and on passing renews
//    the extension and resets to the creature's base attack time;
//  - ChaseMovementGenerator::DoUpdate with UNIT_STATE_NOT_MOVE (rooted or stunned), unless the stop is the creature's
//    own cast (IsMovementPreventedByCasting): every update;
//  - Creature::Update every EXTEND_LEASH_CHECK_INTERVAL (3000 ms) with UNIT_STATE_LOST_CONTROL (stunned, feared,
//    confused, charmed).
struct LocalLeashState {
    uint64_t epoch=0;
    double extendedAt=0;
    double meleeDueAt=0;      // when the melee-range renewal next passes
    double lostControlDueAt=0;
    bool meleeTimerSet=false;
};
struct LocalLeashInput {
    uint64_t combatEpoch=0;
    double now=0;
    double timerSeconds=11;   // GetLeashTimer
    double attackSeconds=2;   // BASE_ATTACK
    bool inMeleeRange=false;
    bool movementPrevented=false; // rooted or stunned, not by its own cast
    bool lostControl=false;       // stunned, feared or confused
    bool taunted=false, worldBoss=false;
    float homeDistance2D2=0;      // squared 2D distance to home
};
inline double localLeashTimerSeconds(uint8_t minLevel) {
    // uint8 arithmetic of GetLeashTimer: below level 20 the modifier wraps and the max keeps 11.
    return std::max(11.0,11.0+double(int(minLevel/10)-2));
}
/// Renews the extension directly (the engagement, a damage hit).
inline void localLeashExtend(LocalLeashState& s,uint64_t epoch,double now){if(s.epoch!=epoch){s={};s.epoch=epoch;}s.extendedAt=now;}
/// One leash check. Returns true when the leash is broken (the creature evades).
inline bool localLeashCheck(LocalLeashState& s,const LocalLeashInput& in) {
    if(s.epoch!=in.combatEpoch){s={};s.epoch=in.combatEpoch;s.extendedAt=in.now;}
    if(!in.worldBoss) {
        if(!s.meleeTimerSet){s.meleeDueAt=in.now+5.0;s.lostControlDueAt=in.now+3.0;s.meleeTimerSet=true;}
        if(in.inMeleeRange) {
            if(in.now>=s.meleeDueAt){s.extendedAt=in.now;s.meleeDueAt=in.now+std::max(0.1,in.attackSeconds);}
        } else s.meleeDueAt=in.now+std::max(0.1,in.attackSeconds);
        if(in.movementPrevented)s.extendedAt=in.now;
        if(in.now>=s.lostControlDueAt){if(in.lostControl)s.extendedAt=in.now;s.lostControlDueAt=in.now+3.0;}
        if(in.now<s.extendedAt+in.timerSeconds)return false;
        if(in.taunted)return false;
    }
    return in.homeDistance2D2>30.f*30.f;
}

// the unreachable-target evade, as AzerothCore 4e80596 runs it WITHOUT mmaps (this realm has no navigation
// mesh). PathGenerator::CalculatePath on a map without a loaded navmesh builds a shortcut (PATHFIND_NORMAL |
// PATHFIND_NOT_USING_PATH) and never fails, so ChaseMovementGenerator::DoUpdate reaches SetCannotReachTarget only
// through Unit::isInAccessiblePlaceFor:
//  - The Ring of Valor (618): the victim below z 28 (the battleground's elevator start time is not carried);
//  - Icecrown Citadel (631): only the static transport check, approximated as both on the ground or both aboard
//    (the gunship's player-pet y bands are not carried);
//  - any other map: the creature and the victim on different transports (a creature is never aboard one here);
//  - then: a victim in liquid (MAP_LIQUID_STATUS_IN_CONTACT) needs Creature::CanEnterWater, any other victim
//    Creature::CanWalk || CanFly. "Above water and falling" counts as water in AC; the client reports only contact.
struct LocalCreatureMobility {
    uint8_t ground=1, swim=0, flight=0; // creature_template_movement (local_creature_movement.hpp)
    bool pet=false;                     // Creature::IsPet
    uint32_t unitFlags=0;               // UNIT_FLAG_*
};
/// Creature::CanFly (the template; IsFlying, the current flight, is not carried).
inline bool localCreatureCanFly(const LocalCreatureMobility& m){return m.flight!=0;}
/// Creature::CanEnterWater: CanSwim (Unit::CanSwim, or not CanFly, or a pet) or the template's Swim.
inline bool localCreatureCanEnterWater(const LocalCreatureMobility& m) {
    bool unitCanSwim=false;
    if(!(m.unitFlags&0x4000u)) { // UNIT_FLAG_CANNOT_SWIM
        if(m.unitFlags&(0x01000000u|0x00000008u))unitCanSwim=true; // UNIT_FLAG_POSSESSED, UNIT_FLAG_PLAYER_CONTROLLED
        else if(m.unitFlags&0x00000800u)unitCanSwim=true;           // UNIT_FLAG_PET_IN_COMBAT
        else unitCanSwim=(m.unitFlags&(0x00000010u|0x00008000u))!=0; // UNIT_FLAG_RENAME | UNIT_FLAG_SWIMMING
    }
    if(unitCanSwim||!localCreatureCanFly(m)||m.pet)return true;
    return m.swim!=0;
}
struct LocalAccessInput {
    uint32_t mapId=0;
    float victimZ=0;
    bool victimInLiquid=false;
    bool victimOnTransport=false, creatureOnTransport=false;
};
/// Unit::isInAccessiblePlaceFor (the victim's place for the creature).
inline bool localVictimAccessible(const LocalCreatureMobility& m,const LocalAccessInput& in) {
    if(in.mapId==618){if(in.victimZ<28.f)return false;}
    else if(in.victimOnTransport!=in.creatureOnTransport)return false; // 631 included, see above
    if(in.victimInLiquid)return localCreatureCanEnterWater(m);
    return m.ground!=0||localCreatureCanFly(m);
}
/// Creature::SetCannotReachTarget with CombatManager's evade timer (EVADE_TIMER_DURATION 10 s, EVADE_REGEN_DELAY 5 s).
struct LocalUnreachableState {
    uint64_t epoch=0, target=0;
    uint32_t timerMs=0;   // CombatManager::_evadeTimer
    uint32_t regenMs=0;   // Creature::m_regenTimer while IsNotReachableAndNeedRegen (CREATURE_REGEN_INTERVAL 2 s)
};
inline constexpr uint32_t kLocalEvadeTimerMs=10000, kLocalEvadeRegenDelayMs=5000;
/// SetCannotReachTarget(target): the same target changes nothing; a new one starts the timer unless it runs already
/// (IsInEvadeMode); clearing it stops the evade (StopEvade).
inline void localSetCannotReach(LocalUnreachableState& s,uint64_t epoch,uint64_t target) {
    if(s.epoch!=epoch){s={};s.epoch=epoch;}
    if(target==s.target)return;
    s.target=target;
    if(target){if(!s.timerMs)s.timerMs=kLocalEvadeTimerMs;}
    else {s.timerMs=0;s.regenMs=0;}
}
/// Creature::IsEvadingAttacks: the evade timer runs or a target is unreachable - attacks on it are evaded.
inline bool localEvadingAttacks(const LocalUnreachableState& s,uint64_t epoch){return s.epoch==epoch&&(s.timerMs||s.target);}
/// Creature::IsNotReachableAndNeedRegen: unreachable and the timer in its last 5 s (CombatManager::IsEvadeRegen).
inline bool localUnreachableRegen(const LocalUnreachableState& s,uint64_t epoch) {
    return s.epoch==epoch&&s.target&&s.timerMs&&s.timerMs<=kLocalEvadeRegenDelayMs;
}
enum class LocalUnreachableAction : uint8_t { None, ContinueRegen, Evade, ClearThreat };
/// CombatManager::Update's timer and UnitAI::EvadeTimerExpired with its defaults (no OnTeleportUnreacheablePlayer
/// script, Creature.Instance.TeleportToUnreachableTarget = 0): in a raid the regen continues (the timer restarts at
/// 5 s); one threat entry or fewer evades; else the unreachable victim's threat is cleared and the target dropped;
/// otherwise evade.
inline LocalUnreachableAction localUnreachableTick(LocalUnreachableState& s,uint64_t epoch,uint32_t elapsedMs,bool raid,
        size_t threatEntries,bool targetThreatened) {
    if(s.epoch!=epoch||!s.timerMs)return LocalUnreachableAction::None;
    if(s.timerMs>elapsedMs){s.timerMs-=elapsedMs;return LocalUnreachableAction::None;}
    s.timerMs=0;
    if(raid){s.timerMs=kLocalEvadeRegenDelayMs;return LocalUnreachableAction::ContinueRegen;}
    if(threatEntries<=1)return LocalUnreachableAction::Evade;
    if(s.target&&targetThreatened){s.target=0;s.regenMs=0;return LocalUnreachableAction::ClearThreat;}
    return LocalUnreachableAction::Evade;
}

} // namespace wowee::game
