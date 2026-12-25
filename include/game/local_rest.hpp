#pragma once
// the rest bonus (Player::SetRestBonus, GetXPRestBonus, SetRestFlag / RemoveRestFlag) and the inns'
// area triggers from generate_tavern_triggers.py.
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
namespace wowee::game {
struct LocalTavernTrigger { uint32_t trigger, faction; };
inline constexpr LocalTavernTrigger kLocalTavernTriggers[] = {
#include "game/local_tavern_triggers_generated.inc"
};
inline constexpr uint8_t kLocalRestFlagTavern = 1, kLocalRestFlagCity = 2; // REST_FLAG_IN_TAVERN / IN_CITY
/// ObjectMgr::IsTavernAreaTrigger for the team's FACTION_MASK_ALLIANCE (2) / HORDE (4).
inline bool localTavernTrigger(uint32_t trigger, bool alliance) {
    const auto it = std::lower_bound(std::begin(kLocalTavernTriggers), std::end(kLocalTavernTriggers), trigger,
        [](const LocalTavernTrigger& r, uint32_t t) { return r.trigger < t; });
    return it != std::end(kLocalTavernTriggers) && it->trigger == trigger && (it->faction & (alliance ? 2u : 4u));
}
/// Player::IsInAreaTriggerRadius with its delta.
inline bool localInAreaTriggerRadius(const LocalAreaTriggerVolume& v, const LocalRealmPlayer& p, float delta) {
    if (v.mapId != p.mapId) return false;
    const float dx = p.x - v.x, dy = p.y - v.y, dz = p.z - v.z;
    if (v.radius > 0) { const float r = v.radius + delta; return dx * dx + dy * dy + dz * dz <= r * r; }
    const float co = std::cos(v.boxYaw), si = std::sin(v.boxYaw);
    return std::abs(co * dx + si * dy) <= v.boxLength * 0.5f + delta &&
           std::abs(-si * dx + co * dy) <= v.boxWidth * 0.5f + delta && std::abs(dz) <= v.boxHeight * 0.5f + delta;
}
/// Player::SetRestBonus: none at the level cap, at most one and a half levels' XP / 2 (RATE_REST_MAX_BONUS 1.5).
inline void localSetRestBonus(LocalRealmPlayer& p, float bonus) {
    if (p.level >= 80 || bonus < 0) bonus = 0;
    p.restBonus = std::min(bonus, float(p.xpToLevel) * 1.5f / 2.0f);
}
/// Player::GetXPRestBonus: as much of the pool as the gain, taken from it.
inline uint32_t localTakeRestBonus(LocalRealmPlayer& p, uint32_t xp) {
    const uint32_t rested = std::min(uint32_t(p.restBonus), xp);
    localSetRestBonus(p, p.restBonus - float(rested));
    return rested;
}
/// SetRestFlag / RemoveRestFlag: the rest time starts with the first flag and ends with the last.
inline void localSetRestFlags(LocalRealmPlayer& p, uint8_t flags, uint32_t now) {
    if (!p.restFlags && flags) p.restTime = now;
    if (!flags) p.restTime = 0;
    p.restFlags = flags;
}
}
