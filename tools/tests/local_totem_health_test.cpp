// 4.55 SpellEffectInfo::CalcValue for totem summon health: the importer
// normalizes DieSides to an inclusive interval; the owner's clamped level adds
// RealPointsPerLevel to both ends before the inclusive roll.
#include "game/local_totems.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;

int main() {
    // Base 4 with DieSides 1 is stored as [5,5]. Level 80, spell level 20:
    // +60 * 2 health.
    auto fixed=localTotemHealthRangeAtLevel(80,20,20,0,5,5,2.f);
    assert(fixed.first==125&&fixed.second==125&&localTotemHealthAtRoll(fixed,999)==125);

    // Base 9, DieSides 5 is [10,14], capped at MaxLevel 60.
    auto rolled=localTotemHealthRangeAtLevel(80,10,20,60,10,14,1.5f);
    assert(rolled.first==70&&rolled.second==74);
    assert(localTotemHealthAtRoll(rolled,0)==70&&localTotemHealthAtRoll(rolled,2)==72&&
           localTotemHealthAtRoll(rolled,999)==74);

    // A BaseLevel above SpellLevel is the subtraction baseline, and a low
    // owner is clamped up to BaseLevel (no level contribution).
    auto low=localTotemHealthRangeAtLevel(5,30,20,0,20,25,-3.f);
    assert(low.first==20&&low.second==25);

    // The runtime bound is also applied after an extreme level term.
    auto bounded=localTotemHealthRangeAtLevel(80,1,1,0,1,2,1000000.f);
    assert(bounded.first==1000000&&bounded.second==1000000);
    std::cout<<"PASS totem health CalcValue level scaling, inclusive roll and bounds\n";
}
