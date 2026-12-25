#pragma once
// The fishing holes (GAMEOBJECT_TYPE_FISHINGHOLE spawns) and their pools (pool_gameobject, pool_pool), from
// tools/local_realm/generate_fishing_holes.py.
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalFishingHole { uint32_t spawn, entry, displayId, mapId; float x, y, z, orientation; uint32_t radius, lootId, minOpens, maxOpens, respawnSecs, pool, event; };
struct LocalFishingPool { uint32_t pool, maxLimit, motherPool; };
struct LocalFishingMotherPool { uint32_t pool, maxLimit; };
inline constexpr LocalFishingHole kLocalFishingHoles[] = {
#define LOCAL_FISHING_HOLES
#include "game/local_fishing_holes_generated.inc"
#undef LOCAL_FISHING_HOLES
};
inline constexpr LocalFishingPool kLocalFishingPools[] = {
#define LOCAL_FISHING_POOLS
#include "game/local_fishing_holes_generated.inc"
#undef LOCAL_FISHING_POOLS
};
inline constexpr LocalFishingMotherPool kLocalFishingMotherPools[] = {
#define LOCAL_FISHING_MOTHERS
#include "game/local_fishing_holes_generated.inc"
#undef LOCAL_FISHING_MOTHERS
};
inline constexpr uint32_t kLocalObjectTypeFishingHole = 25;
inline constexpr float kLocalFishingHoleSearch = 20.5f; // LookupFishingHoleAround(20.0f + CONTACT_DISTANCE)
inline constexpr float kLocalFishingHoleShowRadius = 150.f;
inline const LocalFishingPool* localFishingPool(uint32_t pool) {
    const auto* end = std::end(kLocalFishingPools);
    const auto* it = std::lower_bound(std::begin(kLocalFishingPools), end, pool, [](const LocalFishingPool& r, uint32_t k) { return r.pool < k; });
    return it != end && it->pool == pool ? it : nullptr;
}
inline uint32_t localFishingMotherLimit(uint32_t mother) {
    for (const auto& m : kLocalFishingMotherPools) if (m.pool == mother) return m.maxLimit;
    return 1;
}

} // namespace wowee::game
