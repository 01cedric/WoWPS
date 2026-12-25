// 4.1511 Player::Regenerate(POWER_RAGE): the out-of-combat decay and MOD_POWER_REGEN are summed first and the net is
// applied once per 2 s tick (a net gain does nothing at full rage, a net loss nothing at 0).
#include "game/local_regeneration.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
const LocalSpellDefinition* LocalWorldContent::spell(uint32_t id)const{
    for(const auto& s:spells)if(s.id==id)return &s;return nullptr;
}
static LocalRealmPlayer warrior(uint32_t rage){
    LocalRealmPlayer p;p.classId=1;p.resourceType=LocalResourceType::Rage;
    p.health=p.maxHealth=10000;p.mana=rage;p.maxMana=100;return p;
}
int main(){
    LocalRegenerationRates none;
    // Plain decay: 2 rage per tick out of combat, none in combat, none under INTERRUPT_REGEN.
    {auto p=warrior(10);advanceLocalRegeneration(p,2000,false,none);assert(p.mana==8);}
    {auto p=warrior(10);advanceLocalRegeneration(p,2000,true,none);assert(p.mana==10);}
    {auto r=none;r.interruptRegen=true;auto p=warrior(10);advanceLocalRegeneration(p,2000,false,r);assert(p.mana==10);}
    {auto p=warrior(1);advanceLocalRegeneration(p,4000,false,none);assert(p.mana==0);}
    // A gain larger than the decay (60 tenths per 5 s = 2.4 rage per tick): at full rage nothing changes (before:
    // capped at 100, then 2 taken off -> 98).
    {auto r=none;r.rageTenthsPer5=60;auto p=warrior(100);advanceLocalRegeneration(p,2000,false,r);assert(p.mana==100);}
    // The same gain below full: net +0.4 per tick, carried.
    {auto r=none;r.rageTenthsPer5=60;auto p=warrior(50);
     for(int i=0;i<5;++i)advanceLocalRegeneration(p,2000,false,r);
     assert(p.mana==52);}
    // In combat the gain alone: 2.4 per tick.
    {auto r=none;r.rageTenthsPer5=60;auto p=warrior(50);advanceLocalRegeneration(p,2000,true,r);assert(p.mana==52);}
    // A gain smaller than the decay (Anger Management-like 10 tenths per 5 s = 0.4 per tick): net loss, nothing at 0.
    {auto r=none;r.rageTenthsPer5=10;auto p=warrior(0);advanceLocalRegeneration(p,2000,false,r);assert(p.mana==0);}
    {auto r=none;r.rageTenthsPer5=10;auto p=warrior(10);
     for(int i=0;i<5;++i)advanceLocalRegeneration(p,2000,false,r);
     assert(p.mana==2); // 5 ticks: -10 + floor(5 x 0.4) = -8
    }
    std::cout<<"local_rage_regen_test passed\n";
}
