#pragma once

#include "game/local_gameplay.hpp"
#include <algorithm>

namespace wowee::game::banishment {
inline constexpr uint32_t Crystal=32696, Shard=32569, Portal=23322, Summon=40817, Credit=23327;
inline constexpr uint32_t LifetimeMs=180000, CooldownMs=60000;
inline constexpr float Radius=30.0f;

// AC smart_scripts at 4e80596: SpellHit 40825 sets phase 1, death in
// that phase grants 23327. Restrict the local script to those eight entries.
inline constexpr bool demon(uint32_t entry) {
    switch(entry) {
        case 19973: case 20557: case 22195: case 22201:
        case 22204: case 22291: case 22327: case 22392: return true;
        default: return false;
    }
}

inline bool active(const LocalRealmPlayer& player) {
    return std::any_of(player.quests.begin(),player.quests.end(),[](const auto& q) {
        return (q.id==11026 || q.id==11051) && q.status==LocalQuestStatus::Active;
    });
}

inline bool covers(const LocalRealmNpc& portal, const LocalRealmNpc& victim) {
    if (portal.entry!=Portal || !portal.npcSummoner || !portal.npcSummonTimerMs ||
        portal.dead || portal.npcDespawned || portal.npcUnsummoned ||
        portal.mapId!=victim.mapId || portal.instanceId!=victim.instanceId) return false;
    const float dx=portal.x-victim.x,dy=portal.y-victim.y,dz=portal.z-victim.z;
    return dx*dx+dy*dy+dz*dz<=Radius*Radius;
}
}
