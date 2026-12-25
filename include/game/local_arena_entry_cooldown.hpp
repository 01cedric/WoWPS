#pragma once
#include "game/local_gameplay.hpp"

namespace wowee::game {
// AzerothCore 4e80596cdaa21fa31830522f6f2d7ed8750bfffd,
// Player.cpp:3402-3420. maxDurationMs is the authority's duration recorded
// when this cooldown was started, not its decreasing remaining time.
// An unavailable SpellInfo must be retained by the caller.
inline bool localArenaEntryCooldownRemoved(const LocalSpellDefinition& spell,
                                          uint32_t maxDurationMs,bool infinite) {
    if(spell.sourceIgnoreArenaRestrictions)return true;
    return spell.sourceRecoveryTimeMs<600000u&&spell.sourceCategoryRecoveryTimeMs<600000u&&
           maxDurationMs<600000u&&!infinite;
}
}
