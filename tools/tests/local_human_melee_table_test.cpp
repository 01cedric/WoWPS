#include "game/local_human_melee.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace wowee::game;
int main() {
    LocalRealmPlayer a,v;a.guid=1;v.guid=2;a.level=v.level=80;a.x=0;v.x=1;v.orientation=3.14159265358979323846f;
    LocalMeleeStats as,vs;as.crit=as.offHandCrit=10;vs.dodge=vs.parry=vs.block=10;
    const auto roll=[&](uint32_t value,LocalHumanMeleeModifiers mod={}){return localRollHumanMelee(a,v,as,vs,value,false,false,mod);};
    assert(roll(499)==LocalMeleeOutcome::Miss&&roll(500)==LocalMeleeOutcome::Dodge);
    assert(roll(1499)==LocalMeleeOutcome::Dodge&&roll(1500)==LocalMeleeOutcome::Parry);
    assert(roll(2499)==LocalMeleeOutcome::Parry&&roll(2500)==LocalMeleeOutcome::Block);
    assert(roll(3499)==LocalMeleeOutcome::Block&&roll(3500)==LocalMeleeOutcome::Critical);
    assert(roll(4499)==LocalMeleeOutcome::Critical&&roll(4500)==LocalMeleeOutcome::Hit);
    v.orientation=0;assert(roll(500)==LocalMeleeOutcome::Critical);
    assert(roll(500,{.ignoreDirection=true})==LocalMeleeOutcome::Dodge);
    v.orientation=3.14159265358979323846f;v.castingSpellId=1;
    assert(roll(500)==LocalMeleeOutcome::Critical);v.castingSpellId=0;
    assert(roll(500,{.victimControlled=true})==LocalMeleeOutcome::Critical);
    as.expertise=10;assert(roll(500)==LocalMeleeOutcome::Block);as.expertise=0;
    as.offHand=true;
    assert(localRollHumanMelee(a,v,as,vs,2399)==LocalMeleeOutcome::Miss);
    assert(localRollHumanMelee(a,v,as,vs,500,false,true)==LocalMeleeOutcome::Dodge);as.offHand=false;
    assert(roll(3500,{.critChanceReduction=10})==LocalMeleeOutcome::Hit);
    vs={};as.crit=as.offHandCrit=0;a.level=1;v.level=80;
    for(uint32_t value=0;value<=10000;value+=100) {
        const auto result=roll(value);
        assert(result!=LocalMeleeOutcome::Glancing&&result!=LocalMeleeOutcome::Crushing&&
               result!=LocalMeleeOutcome::Dodge&&result!=LocalMeleeOutcome::Parry&&result!=LocalMeleeOutcome::Block);
    }
    as.hit=std::numeric_limits<float>::quiet_NaN();assert(roll(10000)==LocalMeleeOutcome::Miss);
    std::cout<<"PASS pure human melee table: real player avoidance, front/behind/cast/control, expertise, dual wield, critical reduction, no invented defenses/glancing/crushing and invalid-input refusal\n";
    // No actual damage/phase/equipment-resilience producer or PS4 acceptance.
}
