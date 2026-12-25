#pragma once
#include "game/local_aura_duration.hpp"
namespace wowee::game {
inline bool validLocalRuneAuraSnapshot(const LocalStatAura& a) {
    if(!validLocalAuraDuration(a))return false;
    if(!a.hasRuneAuraSnapshot)return a.runeAuraCounts==std::array<uint8_t,3>{};
    if(!a.applicationDurationMs||a.applicationDurationMs>600000||a.remainingMs>a.applicationDurationMs)return false;
    for(const auto count:a.runeAuraCounts)if(count>6)return false;
    return true;
}
}
