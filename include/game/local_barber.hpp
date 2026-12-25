#pragma once
// The barber shop: GameObject::Use of a GAMEOBJECT_TYPE_BARBER_CHAIR seats the player on it (TeleportTo the chair,
// UNIT_STAND_STATE_SIT_LOW_CHAIR + chairheight) and opens the shop; WorldSession::HandleAlterAppearance takes the
// BarberShopStyle.dbc rows of the player's race and gender and charges Player::GetBarberShopCost
// (tools/local_realm/generate_barber_shop.py).
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalBarberChair { uint32_t spawn, entry, displayId, mapId; float x, y, z, orientation; uint32_t chairHeight; };
struct LocalBarberStyle { uint32_t id, type, race, gender, hairId; };
inline constexpr LocalBarberChair kLocalBarberChairs[] = {
#define LOCAL_BARBER_CHAIRS
#include "game/local_barber_generated.inc"
#undef LOCAL_BARBER_CHAIRS
};
inline constexpr LocalBarberStyle kLocalBarberStyles[] = {
#define LOCAL_BARBER_STYLES
#include "game/local_barber_generated.inc"
#undef LOCAL_BARBER_STYLES
};
inline constexpr float kLocalBarberCostBase[] = {
#define LOCAL_BARBER_COSTS
#include "game/local_barber_generated.inc"
#undef LOCAL_BARBER_COSTS
};
inline constexpr uint64_t kLocalBarberChairGuidBase = 0x0B4B000000000000ULL;
inline constexpr uint64_t localBarberChairGuid(const LocalBarberChair& c) { return kLocalBarberChairGuidBase | c.spawn; }
inline constexpr float kLocalBarberChairUseDistance = 3.0f;    // GameObject::GetInteractionDistance (BARBER_CHAIR)
inline constexpr float kLocalBarberChairSearchDistance = 5.0f; // HandleAlterAppearance's FindNearestGameObjectOfType
inline constexpr uint8_t kLocalBarberStyleHair = 0, kLocalBarberStyleFacial = 2, kLocalBarberStyleSkin = 3;

/// The chair named by `guid` (any chair when 0) nearest the player within `distance`.
inline const LocalBarberChair* localBarberChairNear(const LocalRealmPlayer& p, float distance, uint64_t guid = 0) {
    if (p.instanceId) return nullptr;
    const LocalBarberChair* best = nullptr;
    float limit = distance * distance;
    for (const auto& c : kLocalBarberChairs) {
        if (c.mapId != p.mapId || (guid && localBarberChairGuid(c) != guid)) continue;
        const float dx = c.x - p.x, dy = c.y - p.y, dz = c.z - p.z, d = dx * dx + dy * dy + dz * dz;
        if (d <= limit) { limit = d; best = &c; }
    }
    return best;
}
inline const LocalBarberStyle* localBarberStyle(uint32_t id) {
    const auto* end = std::end(kLocalBarberStyles);
    const auto* it = std::lower_bound(std::begin(kLocalBarberStyles), end, id, [](const LocalBarberStyle& r, uint32_t k) { return r.id < k; });
    return it != end && it->id == id ? it : nullptr;
}
/// The style row of `type` for the player's race and gender, or null.
inline const LocalBarberStyle* localBarberStyleFor(const LocalRealmPlayer& p, uint32_t id, uint8_t type) {
    const auto* s = localBarberStyle(id);
    return s && s->type == type && s->race == p.race && s->gender == p.gender ? s : nullptr;
}
/// Player::GetBarberShopCost: nothing when nothing changes; otherwise the level's gtBarberShopCostBase for a new hair
/// style, half of it for a new colour of the same style, three quarters for new facial hair and for a new skin colour.
inline uint32_t localBarberShopCost(const LocalRealmPlayer& p, uint8_t hairStyle, uint8_t hairColor, uint8_t facialHair, const LocalBarberStyle* skin) {
    if (p.hairStyle == hairStyle && p.hairColor == hairColor && p.facialHair == facialHair && (!skin || skin->hairId == p.skin)) return 0;
    const uint32_t level = std::clamp<uint32_t>(p.level, 1, uint32_t(std::size(kLocalBarberCostBase)));
    const float base = kLocalBarberCostBase[level - 1];
    float cost = 0;
    if (p.hairStyle != hairStyle) cost += base;
    if (p.hairColor != hairColor && p.hairStyle == hairStyle) cost += base * 0.5f;
    if (p.facialHair != facialHair) cost += base * 0.75f;
    if (skin && p.skin != skin->hairId) cost += base * 0.75f;
    return uint32_t(cost);
}

} // namespace wowee::game
