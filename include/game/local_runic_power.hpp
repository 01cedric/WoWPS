#pragma once
#include "game/local_gameplay.hpp"
#include <algorithm>
namespace wowee::game {
inline bool validLocalRunicPower(const LocalRealmPlayer& p){
    return p.runicPowerTenths<10&&(!p.runicPowerTenths||
        (p.resourceType==LocalResourceType::RunicPower&&!p.dead&&p.health&&p.mana<p.maxMana));
}
// Unit::ModifyPower preserves internal power units. Keep a sub-point carry
// rather than truncating every individual energize/AMS hit to UI points.
inline void localAddRunicPower(LocalRealmPlayer& p,uint64_t tenths) {
    if(p.resourceType!=LocalResourceType::RunicPower||p.dead||!p.health)return;
    const uint64_t capacity=uint64_t(p.maxMana)*10;
    const uint64_t current=std::min(capacity,uint64_t(p.mana)*10+std::min(unsigned(p.runicPowerTenths),9u));
    const uint64_t next=current+std::min(tenths,capacity-current);
    p.mana=uint32_t(next/10);p.runicPowerTenths=uint8_t(next%10);
}
inline void localDecayRunicPower(LocalRealmPlayer& p,uint64_t ticks) {
    if(p.resourceType!=LocalResourceType::RunicPower)return;
    const uint64_t current=std::min(uint64_t(p.maxMana)*10,uint64_t(p.mana)*10+std::min(unsigned(p.runicPowerTenths),9u));
    // The reference loses 30 internal units per two-second regeneration tick.
    const uint64_t loss=ticks>=current/30+1?current:std::min(current,ticks*30);
    const uint64_t next=current-loss;
    p.mana=uint32_t(next/10);p.runicPowerTenths=uint8_t(next%10);
}
}
