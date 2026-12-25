#pragma once
#include "game/local_gameplay.hpp"
#include <algorithm>
namespace wowee::game {
// Pinned Spell::CheckCast location gates, not IDs or modified cooldowns.
inline const char* localPvpSpellRefusal(const LocalSpellDefinition& d,uint32_t mapType,bool assigned) {
    if(d.sourceOnlyBattlegrounds&&!assigned)return "This spell requires battleground membership";
    if(mapType==4&&(d.sourceNotInArena||(std::max(d.sourceRecoveryTimeMs,d.sourceCategoryRecoveryTimeMs)>=600000&&!d.sourceIgnoreArenaRestrictions)))
        return "This spell cannot be used in an arena";
    return nullptr;
}
}
