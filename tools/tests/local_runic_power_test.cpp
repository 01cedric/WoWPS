#include "game/local_runic_power.hpp"
#include "game/local_regeneration.hpp"
#include "game/local_stat_auras.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace wowee::game;
// Lookup-only fixture; the DK integration suite also exercises the production
// LocalWorldContent implementation with the full Gameplay translation unit.
const LocalSpellDefinition* LocalWorldContent::spell(uint32_t id)const{
    for(const auto& s:spells)if(s.id==id)return &s;return nullptr;
}
int main(){
    LocalRealmPlayer p;p.classId=6;p.resourceType=LocalResourceType::RunicPower;
    p.health=p.maxHealth=10000;p.mana=0;p.maxMana=100;
    for(unsigned i=0;i<10;++i)localAddRunicPower(p,7);
    assert(p.mana==7&&!p.runicPowerTenths);
    localAddRunicPower(p,7);assert(p.mana==7&&p.runicPowerTenths==7);
    localAddRunicPower(p,20);assert(p.mana==9&&p.runicPowerTenths==7);
    localAddRunicPower(p,std::numeric_limits<uint64_t>::max());
    assert(p.mana==100&&!p.runicPowerTenths);
    p.mana=99;p.runicPowerTenths=9;localAddRunicPower(p,2);
    assert(p.mana==100&&!p.runicPowerTenths);
    // Exactly three whole points leave the seven-tenths remainder intact;
    // the next tick consumes it too. Huge elapsed tick counts cannot overflow.
    p.mana=3;p.runicPowerTenths=7;localDecayRunicPower(p,1);
    assert(!p.mana&&p.runicPowerTenths==7);
    localDecayRunicPower(p,1);assert(!p.mana&&!p.runicPowerTenths);
    p.mana=99;p.runicPowerTenths=9;localDecayRunicPower(p,std::numeric_limits<uint64_t>::max());
    assert(!p.mana&&!p.runicPowerTenths);
    p.resourceType=LocalResourceType::Mana;localAddRunicPower(p,100);
    assert(!p.mana);
    p.resourceType=LocalResourceType::RunicPower;p.dead=true;localAddRunicPower(p,100);
    assert(!p.mana);p.dead=false;
    LocalRegenerationRates rates;
    p.mana=3;p.runicPowerTenths=7;
    assert(advanceLocalRegeneration(p,2000,false,rates)&&!p.mana&&p.runicPowerTenths==7);
    assert(advanceLocalRegeneration(p,2000,false,rates)&&!p.mana&&!p.runicPowerTenths);
    p.mana=3;p.runicPowerTenths=7;
    advanceLocalRegeneration(p,2000,true,rates);assert(p.mana==3&&p.runicPowerTenths==7);
    rates.interruptRegen=true;advanceLocalRegeneration(p,2000,false,rates);
    assert(p.mana==3&&p.runicPowerTenths==7);
    p.dead=true;p.health=0;advanceLocalRegeneration(p,1,false,rates);
    assert(!p.runicPowerTenths);p.dead=false;p.health=10000;p.mana=0;
    // Actual AMS absorb helper: ten 50-damage hits absorb 37 each and
    // energize floor(37*20/100)=7 INTERNAL units each, totaling 7 UI points.
    LocalWorldContent c;LocalSpellDefinition shell;shell.id=48707;
    shell.buffAbsorb=1;shell.absorbSchoolMask=126;
    shell.antiMagicAbsorbPct=75;shell.antiMagicHealthPct=50;c.spells={shell};
    LocalStatAura a;a.spellId=48707;a.remainingMs=5000;a.absorbRemaining=5000;
    p.statAuras={a};
    for(unsigned i=0;i<10;++i)assert(localAbsorbDamage(p,c,50,4)==13);
    assert(p.mana==7&&!p.runicPowerTenths&&p.statAuras[0].absorbRemaining==4630);
    std::cout<<"PASS runic-power tenths: small AMS hits, repeated energize, cap, overflow, fractional decay, combat/interrupt, wrong resource and death\n";
}
