// 4.1546 CPU-side regression tests of the package 3 environmental rules (local_environment_rules.hpp):
// Player::HandleFall's damage, Player::IsImmuneToEnvironmentalDamage and the fall death's durability rule.
#include "game/local_environment_rules.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
using namespace wowee::game;

static LocalFallInput drop(float z,uint32_t maxHealth=10000){LocalFallInput in;in.zDiff=z;in.maxHealth=maxHealth;return in;}

static void fallDamage(){
    // Below MIN_FALL_DMG_DIST (13.48) nothing; from there the line 0.018 * z - 0.2426.
    assert(localFallDamage(drop(13.47f))==0);
    // 14 units: 0.018*14-0.2426 = 0.0094 -> 94 of 10000 (the earlier 14.57 gate charged nothing here).
    {const uint32_t d=localFallDamage(drop(14.f));assert(d>=93&&d<=94);}
    // 30 units: 0.2974 -> 2974.
    {const uint32_t d=localFallDamage(drop(30.f));assert(d>=2973&&d<=2974);}
    // Past ~69 units the whole bar, capped.
    assert(localFallDamage(drop(70.f))==10000);
    assert(localFallDamage(drop(500.f))==10000);
    // The safe fall comes off the height in the formula only: the gate still reads the raw drop.
    {auto in=drop(14.f);in.safeFall=1.f;assert(localFallDamage(in)==0);} // 0.018*13-0.2426 < 0
    {auto in=drop(40.f);in.safeFall=20.f;const uint32_t d=localFallDamage(in);assert(d>=1173&&d<=1174);} // 0.018*20-0.2426
    // Hover / feather fall / fly, dead, physical immunity: nothing.
    {auto in=drop(40.f);in.hoverOrFeatherFall=true;assert(localFallDamage(in)==0);}
    {auto in=drop(40.f);in.flying=true;assert(localFallDamage(in)==0);}
    {auto in=drop(40.f);in.dead=true;assert(localFallDamage(in)==0);}
    {auto in=drop(40.f);in.physicalImmune=true;assert(localFallDamage(in)==0);}
    // Gust of Wind: half the maximum health whatever the drop (once damage is due); Divine Protection halves.
    {auto in=drop(20.f);in.gustOfWind=true;assert(localFallDamage(in)==5000);}
    {auto in=drop(200.f);in.gustOfWind=true;assert(localFallDamage(in)==5000);}
    {auto in=drop(200.f);in.gustOfWind=true;in.divineProtection=true;assert(localFallDamage(in)==2500);}
    {auto in=drop(200.f);in.divineProtection=true;assert(localFallDamage(in)==5000);}
    {auto in=drop(30.f);in.divineProtection=true;const uint32_t d=localFallDamage(in);assert(d>=1486&&d<=1487);}
    // A low-level character whose share truncates to zero takes nothing (no Gust of Wind override then).
    {auto in=drop(13.5f,100);in.gustOfWind=true;assert(localFallDamage(in)==0);}
    // Malformed input.
    assert(localFallDamage(drop(std::numeric_limits<float>::quiet_NaN()))==0);
    assert(localFallDamage(drop(std::numeric_limits<float>::infinity()))==0);
    assert(localFallDamage(drop(40.f,0))==0);
}

static void environmentImmunity(){
    // Any school immunity (isTotalImmune's mask & SPELL_SCHOOL_MASK_ALL) refuses every type but the void.
    assert(!localEnvironmentImmune(kLocalEnvironmentFall,false,0));
    assert(localEnvironmentImmune(kLocalEnvironmentFall,false,127));
    assert(localEnvironmentImmune(1,false,1));   // drowning under a physical immunity
    assert(localEnvironmentImmune(3,false,4));   // lava under a fire immunity
    assert(localEnvironmentImmune(0,true,0));    // dead
    assert(!localEnvironmentImmune(kLocalEnvironmentVoid,false,127));
    assert(!localEnvironmentImmune(kLocalEnvironmentVoid,true,0));
    assert(!localEnvironmentImmune(3,false,0x80)); // no school bit
}

static void durability(){
    assert(localEnvironmentDeathCostsDurability(kLocalEnvironmentFall));
    for(uint8_t t:{0,1,3,4,5,6,0xff})assert(!localEnvironmentDeathCostsDurability(t));
}

int main(){
    fallDamage();environmentImmunity();durability();
    std::cout<<"local_environment_rules_test passed\n";
    return 0;
}
