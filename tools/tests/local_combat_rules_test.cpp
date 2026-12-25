// 4.1513 CPU-side regression tests of the package 4 rules split into local_combat_rules.hpp (rounds 1-6):
// the cast's reaction to damage, the interrupt effect, heal absorb, the creature spell hit, the healing threat split
// and the leash.
#include "game/local_combat_rules.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;

static LocalCastDamageInput casting(uint32_t damage,uint32_t flags){
    LocalCastDamageInput in;in.damage=damage;in.casting=true;in.interruptFlags=flags;in.castTotalMs=2500;in.castRemainingMs=1500;return in;
}
static void castReaction(){
    // A pushback cast (0x02) is delayed by 500 ms.
    {auto r=localCastDamageReaction(casting(100,2));assert(!r.skip&&!r.interrupt&&r.pushbackMs==500);}
    // The delay never runs past the original length (1000 ms elapsed -> at most 1000; elapsed 200 -> 200).
    {auto in=casting(100,2);in.castRemainingMs=2300;assert(localCastDamageReaction(in).pushbackMs==200);}
    // Twice at most.
    {auto in=casting(100,2);in.pushbackCount=2;assert(localCastDamageReaction(in).pushbackMs==0);}
    // The reduction: 70 % -> 150 ms; 100 % -> none.
    {auto in=casting(100,2);in.reductionPct=70;assert(localCastDamageReaction(in).pushbackMs==150);}
    {auto in=casting(100,2);in.reductionPct=130;assert(localCastDamageReaction(in).pushbackMs==0);}
    // SPELL_ATTR6_NO_PUSHBACK.
    {auto in=casting(100,2);in.castNoPushback=true;assert(localCastDamageReaction(in).pushbackMs==0);}
    // ABORT_ON_DMG (0x10) interrupts, even with the pushback flag.
    {auto r=localCastDamageReaction(casting(100,0x12));assert(r.interrupt&&r.pushbackMs==0);}
    // No damage left: only an absorbed hit counts (it interrupts an abort-on-damage cast, but never pushes back).
    {auto in=casting(0,0x12);in.absorbed=false;assert(localCastDamageReaction(in).skip);}
    {auto in=casting(0,0x12);in.absorbed=true;assert(localCastDamageReaction(in).interrupt);}
    {auto in=casting(0,2);in.absorbed=true;auto r=localCastDamageReaction(in);assert(!r.interrupt&&r.pushbackMs==0);}
    // The source's SPELL_ATTR4_NO_PUSHBACK or a channel destination skips the block (4.1488, 4.1496).
    {auto in=casting(100,0x12);in.sourceNoCausePushback=true;assert(localCastDamageReaction(in).skip);}
    {auto in=casting(100,0x12);in.sourceDstChannel=true;assert(localCastDamageReaction(in).skip);}
    // A channel is delayed when damage is left, never interrupted or pushed back here.
    {LocalCastDamageInput in;in.damage=50;in.channeling=true;in.interruptFlags=0x12;auto r=localCastDamageReaction(in);assert(r.delayChannel&&!r.interrupt);}
    {LocalCastDamageInput in;in.damage=0;in.absorbed=true;in.channeling=true;assert(!localCastDamageReaction(in).delayChannel);}
    // Nothing being cast: nothing happens.
    {LocalCastDamageInput in;in.damage=50;auto r=localCastDamageReaction(in);assert(!r.skip&&!r.interrupt&&!r.delayChannel&&!r.pushbackMs);}
}
static void interruptEffect(){
    // Silence prevention with the INTERRUPT bit: interrupted (cast and channel read their own flags).
    assert(localCastInterruptibleByEffect(1,false,0x8,0));
    assert(localCastInterruptibleByEffect(1,true,0,0x8));
    assert(!localCastInterruptibleByEffect(1,true,0x8,0)); // a channel reads ChannelInterruptFlags
    // A profession or Hearthstone (no INTERRUPT bit) or a pacify-prevention spell goes on (4.1509).
    assert(!localCastInterruptibleByEffect(1,false,0x7,0));
    assert(!localCastInterruptibleByEffect(2,false,0x8,0));
    assert(!localCastInterruptibleByEffect(0,false,0x8,0));
}
static void healAbsorb(){
    uint32_t a=300,b=500;LocalHealAbsorbSlot s[2]={{&a,127},{&b,127}};uint32_t absorbed=0;
    // The first aura takes what it can, the second the rest.
    assert(localConsumeHealAbsorb(s,2,400,127,&absorbed)==0&&absorbed==400&&a==0&&b==400);
    // A heal larger than what is left: the rest goes through.
    assert(localConsumeHealAbsorb(s,2,1000,127,&absorbed)==600&&absorbed==400&&b==0);
    // An emptied or school-mismatched aura takes nothing.
    uint32_t c=100;LocalHealAbsorbSlot t[2]={{&a,127},{&c,4}};
    assert(localConsumeHealAbsorb(t,2,50,2,&absorbed)==50&&absorbed==0&&c==100);
    assert(localConsumeHealAbsorb(t,2,50,4,&absorbed)==0&&c==50);
    assert(localConsumeHealAbsorb(nullptr,0,70)==70);
}
static void creatureSpellHit(){
    // Same level: 96 % -> 4 % miss; +2: 94 % -> 6 %; +3 at a creature: 83 % -> 17 %; at a player: 87 % -> 13 %.
    assert(localMagicMissBasisPoints(80,80,false)==400);
    assert(localMagicMissBasisPoints(82,80,false)==600);
    assert(localMagicMissBasisPoints(83,80,false)==1700);
    assert(localMagicMissBasisPoints(83,80,true)==1300);
    // Lower victims hit more, capped at 100 % (miss 0); far higher victims are capped at 1 % hit.
    assert(localMagicMissBasisPoints(70,80,false)==0);
    assert(localMagicMissBasisPoints(100,80,false)==9900);
    // The victim's spell-hit-taken bonus.
    assert(localMagicMissBasisPoints(83,80,false,5)==1200);
}
static void threatSplit(){
    // 1000 over 3: 334, 333, 333; the remainder goes to the lowest guids.
    assert(localAssistThreatShare(1000,3,0)==334&&localAssistThreatShare(1000,3,1)==333&&localAssistThreatShare(1000,3,2)==333);
    uint64_t sum=0;for(size_t i=0;i<7;++i)sum+=localAssistThreatShare(1001,7,i);assert(sum==1001);
    assert(localAssistThreatShare(5,0,0)==0);
}
static LocalLeashInput leash(double now,float homeYards){
    LocalLeashInput in;in.combatEpoch=1;in.now=now;in.timerSeconds=11;in.attackSeconds=2;in.homeDistance2D2=homeYards*homeYards;return in;
}
static void leashRules(){
    assert(localLeashTimerSeconds(5)==11&&localLeashTimerSeconds(19)==11&&localLeashTimerSeconds(30)==12&&localLeashTimerSeconds(80)==17);
    // Engaged at 0, 40 yd from home: holds for 11 s, then breaks.
    {LocalLeashState s;assert(!localLeashCheck(s,leash(0,40)));assert(!localLeashCheck(s,leash(10.9,40)));assert(localLeashCheck(s,leash(11.1,40)));}
    // Within 30 yd of home it never breaks.
    {LocalLeashState s;localLeashCheck(s,leash(0,20));assert(!localLeashCheck(s,leash(60,20)));}
    // A damage hit renews (localLeashExtend).
    {LocalLeashState s;localLeashCheck(s,leash(0,40));localLeashExtend(s,1,8);assert(!localLeashCheck(s,leash(18,40)));assert(localLeashCheck(s,leash(19.1,40)));}
    // Melee range renews once per attack time, the first after 5 s; the timer stands still out of range.
    {LocalLeashState s;auto in=leash(0,40);in.inMeleeRange=true;localLeashCheck(s,in);
     in.now=4.9;localLeashCheck(s,in);assert(s.extendedAt==0);
     in.now=5.0;localLeashCheck(s,in);assert(s.extendedAt==5.0);
     in.now=6.0;localLeashCheck(s,in);assert(s.extendedAt==5.0); // not every check (before 4.1513: every check)
     in.now=7.0;localLeashCheck(s,in);assert(s.extendedAt==7.0);
     in.inMeleeRange=false;in.now=8.5;localLeashCheck(s,in); // out of range: due = 10.5
     in.inMeleeRange=true;in.now=9.0;localLeashCheck(s,in);assert(s.extendedAt==7.0);
     in.now=10.5;localLeashCheck(s,in);assert(s.extendedAt==10.5);}
    // Standing in melee range keeps it engaged far past the timer.
    {LocalLeashState s;auto in=leash(0,40);in.inMeleeRange=true;bool broken=false;
     for(double t=0;t<60;t+=0.5){in.now=t;broken|=localLeashCheck(s,in);}assert(!broken);}
    // Rooted or stunned (not by its own cast): renewed every check.
    {LocalLeashState s;auto in=leash(0,40);in.movementPrevented=true;localLeashCheck(s,in);in.now=30;assert(!localLeashCheck(s,in));assert(s.extendedAt==30);}
    // Lost control (fear, confuse) every 3 s.
    {LocalLeashState s;auto in=leash(0,40);in.lostControl=true;localLeashCheck(s,in);
     in.now=2.9;localLeashCheck(s,in);assert(s.extendedAt==0);in.now=3.0;localLeashCheck(s,in);assert(s.extendedAt==3.0);
     bool broken=false;for(double t=3;t<40;t+=1){in.now=t;broken|=localLeashCheck(s,in);}assert(!broken);}
    // A taunt holds; a world boss ignores the timer and keeps only the radius.
    {LocalLeashState s;auto in=leash(0,40);localLeashCheck(s,in);in.now=20;in.taunted=true;assert(!localLeashCheck(s,in));}
    {LocalLeashState s;auto in=leash(0,40);in.worldBoss=true;assert(localLeashCheck(s,in));}
    // A new engagement (combat epoch) starts the leash over.
    {LocalLeashState s;localLeashCheck(s,leash(0,40));auto in=leash(30,40);in.combatEpoch=2;assert(!localLeashCheck(s,in));assert(s.epoch==2&&s.extendedAt==30);}
}
// 4.1517 Unit::isInAccessiblePlaceFor without mmaps and the unreachable evade timer.
static void unreachableRules(){
    LocalCreatureMobility walker;                      // no movement row: Ground 1, Swim 0, Flight 0
    LocalCreatureMobility flyer;flyer.ground=0;flyer.flight=1;
    LocalCreatureMobility swimmingFlyer=flyer;swimmingFlyer.swim=1;
    LocalCreatureMobility fish;fish.ground=0;fish.swim=1;
    LocalAccessInput land;land.mapId=0;
    LocalAccessInput water=land;water.victimInLiquid=true;
    // Creature::CanSwim: a creature that cannot fly can always enter water; a flyer needs Swim or a swim unit flag.
    assert(localVictimAccessible(walker,water)&&localVictimAccessible(walker,land));
    assert(!localVictimAccessible(flyer,water)&&localVictimAccessible(flyer,land));
    assert(localVictimAccessible(swimmingFlyer,water));
    {auto f=flyer;f.unitFlags=0x8000u;assert(localVictimAccessible(f,water));f.unitFlags|=0x4000u;assert(!localVictimAccessible(f,water));}
    {auto f=flyer;f.pet=true;assert(localVictimAccessible(f,water));}
    // A creature without Ground or Flight (a fish) cannot reach a victim on land.
    assert(localVictimAccessible(fish,water)&&!localVictimAccessible(fish,land));
    // Different transports; the Ring of Valor's floor.
    {auto t=land;t.victimOnTransport=true;assert(!localVictimAccessible(walker,t));}
    {LocalAccessInput r;r.mapId=618;r.victimZ=27.f;assert(!localVictimAccessible(walker,r));r.victimZ=29.f;assert(localVictimAccessible(walker,r));}
    // SetCannotReachTarget: the 10 s timer, evading attacks meanwhile, the regen window in its last 5 s.
    {LocalUnreachableState s;localSetCannotReach(s,1,77);assert(s.timerMs==10000&&localEvadingAttacks(s,1));
     assert(!localUnreachableRegen(s,1));
     assert(localUnreachableTick(s,1,4000,false,1,true)==LocalUnreachableAction::None);assert(!localUnreachableRegen(s,1));
     assert(localUnreachableTick(s,1,1000,false,1,true)==LocalUnreachableAction::None);assert(localUnreachableRegen(s,1));
     // The same target again does not restart the timer.
     localSetCannotReach(s,1,77);assert(s.timerMs==5000);
     // One threat entry: evade on expiry.
     assert(localUnreachableTick(s,1,5000,false,1,true)==LocalUnreachableAction::Evade);}
    // Several threat entries: the unreachable victim's threat is cleared instead.
    {LocalUnreachableState s;localSetCannotReach(s,1,77);assert(localUnreachableTick(s,1,10000,false,3,true)==LocalUnreachableAction::ClearThreat);
     assert(s.target==0&&!localEvadingAttacks(s,1));}
    // Several entries, the victim not on the list: evade.
    {LocalUnreachableState s;localSetCannotReach(s,1,77);assert(localUnreachableTick(s,1,10000,false,3,false)==LocalUnreachableAction::Evade);}
    // Raid: the regen continues, the timer restarts at 5 s and the creature keeps evading attacks.
    {LocalUnreachableState s;localSetCannotReach(s,1,77);assert(localUnreachableTick(s,1,10000,true,1,true)==LocalUnreachableAction::ContinueRegen);
     assert(s.timerMs==5000&&localUnreachableRegen(s,1)&&localEvadingAttacks(s,1));}
    // Reachable again: StopEvade.
    {LocalUnreachableState s;localSetCannotReach(s,1,77);localSetCannotReach(s,1,0);assert(!s.timerMs&&!localEvadingAttacks(s,1));
     assert(localUnreachableTick(s,1,20000,false,1,true)==LocalUnreachableAction::None);}
    // A new engagement starts over.
    {LocalUnreachableState s;localSetCannotReach(s,1,77);assert(!localEvadingAttacks(s,2));localSetCannotReach(s,2,0);assert(s.epoch==2&&!s.target);}
}
int main(){
    castReaction();interruptEffect();healAbsorb();creatureSpellHit();threatSplit();leashRules();unreachableRules();
    std::cout<<"local_combat_rules_test passed\n";
}
