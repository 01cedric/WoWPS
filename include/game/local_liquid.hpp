#pragma once
// P20 the server-side liquid status (Map::GetLiquidData) the authority asks for its creatures, from the liquid the host
// already reads out of the client's own ADTs (local_map_area.hpp: MH2O, or MCLQ in the older tiles, per 128 x 128 square).
//
// Reference: AzerothCore 4e80596.
//   GridTerrainData::GetLiquidData   Grids/GridTerrainData.cpp:530-616 - the liquid level of the square's grid vertex, the
//       ground level (getHeight), "liquid_level >= ground_level && z >= ground_level - 0.2", and the status by the
//       delta level - z against the unit's collision height (UNDER_WATER, IN_WATER, WATER_WALK within 0.1 yd above,
//       ABOVE_WATER).
//   Map::GetLiquidData               Maps/Map.cpp:1314-1395 - the vmap (WMO group) liquid first, the grid's where the
//       point is not inside a WMO interior.
//   Creature::UpdateMovementFlags    Entities/Creature/Creature.cpp:3447-3507 - Swim on UNDER_WATER, or on IN_WATER /
//       WATER_WALK when z - DepthLevel > 0.75 x the collision height (shallow water), and SetSwim(CanSwim() && Swim):
//       Creature::SetSwim sends SMSG_SPLINE_MOVE_START_SWIM / SMSG_SPLINE_MOVE_STOP_SWIM to the set.
//
//   Map::GetFullTerrainStatusForPosition Maps/Map.cpp:1396-1534 - what WorldObject::UpdatePositionData hands a unit
//       (its _liquidData): the vmap floor against the grid height, the WMO group's liquid (WmoLiquid::GetLiquidHeight
//       over the MLIQ tiles, or a flat level at the group box's top) above that floor with the area's
//       LiquidTypeOverride, then the grid liquid where the group is no WMO interior (MOGP flag 0x2000) and its level is
//       above the WMO floor (LocalMapArea::liquidData, P20).
//
// Deviations (documented, not hidden):
//   - The dynamic tree (a game object's WMO: the Lich King's platform, the transports) gives no liquid.
//   - The unit's collision height is DEFAULT_COLLISION_HEIGHT (kLocalCollisionHeight): the realm imports no
//     CreatureModelData, as its line of sight already says.
#include <cstdint>
#include <functional>

namespace wowee::game {

// ZLiquidStatus (Map.h): LIQUID_MAP_NO_WATER 0x0, ABOVE_WATER 0x1, WATER_WALK 0x2, IN_WATER 0x4, UNDER_WATER 0x8.
inline constexpr uint8_t kLocalLiquidNoWater = 0x0, kLocalLiquidAboveWater = 0x1, kLocalLiquidWaterWalk = 0x2,
    kLocalLiquidInWater = 0x4, kLocalLiquidUnderWater = 0x8;
// P20 the liquid type flags (GridTerrainData.h MAP_LIQUID_TYPE_*): 1 << LiquidType.dbc's Type, and dark water.
inline constexpr uint8_t kLocalLiquidTypeWater = 0x01, kLocalLiquidTypeOcean = 0x02, kLocalLiquidTypeMagma = 0x04,
    kLocalLiquidTypeSlime = 0x08, kLocalLiquidTypeDarkWater = 0x10;

/// LiquidData: the status, the liquid's surface (Level) and the ground under it (DepthLevel); P20 the LiquidType.dbc
/// entry (Entry) and the type flags (Flags, kLocalLiquidType*); kind the same as one number (1 water, 2 ocean, 3 magma,
/// 4 slime, 5 dark water - localLiquidKind).
struct LocalLiquidData {
    uint8_t status = kLocalLiquidNoWater, kind = 0;
    float level = 0.f, depthLevel = 0.f;
    uint32_t entry = 0;
    uint8_t flags = 0;
};

/// P20 the flags as one kind: dark water first, else the lowest type bit's Type + 1; 0 for none.
inline uint8_t localLiquidKind(uint8_t flags) {
    if (flags & kLocalLiquidTypeDarkWater) return 5;
    for (uint8_t i = 0; i < 4; ++i) if (flags & (1u << i)) return uint8_t(i + 1);
    return 0;
}

/// P20 the status by the depth below the surface (the tail of GetLiquidData / GetFullTerrainStatusForPosition).
inline uint8_t localLiquidStatus(float level, float z, float collisionHeight) {
    const float delta = level - z;
    return delta > collisionHeight ? kLocalLiquidUnderWater : delta > 0.f ? kLocalLiquidInWater
         : delta > -0.1f ? kLocalLiquidWaterWalk : kLocalLiquidAboveWater;
}

/// (mapId, x, y, z, collisionHeight) in server coordinates -> the liquid there; NO_WATER where unknown.
using LocalLiquidSampler = std::function<LocalLiquidData(uint32_t, float, float, float, float)>;

/// GridTerrainData::GetLiquidData's test and status for one square: its liquid level and the ground level under it.
inline LocalLiquidData localGridLiquidData(float level, float ground, float z, float collisionHeight, uint8_t kind) {
    LocalLiquidData out;
    if (!kind || !(level >= ground) || !(z >= ground - 0.2f)) return out;
    out.kind = kind; out.level = level; out.depthLevel = ground;
    const float delta = level - z;
    out.status = delta > collisionHeight ? kLocalLiquidUnderWater : delta > 0.f ? kLocalLiquidInWater
               : delta > -0.1f ? kLocalLiquidWaterWalk : kLocalLiquidAboveWater;
    return out;
}

/// Creature::UpdateMovementFlags' Swim: under the surface, or in water deeper than three quarters of the body.
inline bool localLiquidSwim(const LocalLiquidData& l, float z, float collisionHeight) {
    if (l.status == kLocalLiquidUnderWater) return true;
    if (l.status == kLocalLiquidInWater || l.status == kLocalLiquidWaterWalk) return z - l.depthLevel > collisionHeight * 0.75f;
    return false;
}

} // namespace wowee::game
