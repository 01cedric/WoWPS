#pragma once
// P03 the realm's static collision at runtime: VMAP line of sight, the first static hit and the static floor,
// built tile by tile from the player's own client data (the ADT placements, the WMO group collision meshes and the M2
// bounding meshes) through the client's asset source - no extracted vmap files, nothing Blizzard-derived in this
// repository.
//
// Reference: AzerothCore 4e80596.
//   StaticMapTree::isInLineOfSight / getIntersectionTime    Collision/Maps/MapTree.cpp:129-149 - the non-finite guard,
//       the 1e-10 early "visible", the unit ray and the stop-at-first-hit test.
//   StaticMapTree::getObjectHitPos                          MapTree.cpp:156-196 - the nearest hit along the segment.
//   StaticMapTree::getHeight                                MapTree.cpp:200-212 - a downward ray from z over maxSearchDist.
//   WorldModel::IntersectRay                                Models/WorldModel.cpp:542-565 - ModelIgnoreFlags::M2.
//   vmap4_extractor wmo.cpp:396-416                         the MOPY collision-triangle filter (collision flag, render
//       face without the detail flag, or the collision-only material 0xFF).
//   vmap4_extractor wmo.cpp:505-519 WMOGroup::ShouldSkip    unreachable groups (0x80), antiportals (0x4000000 or a group
//       named "antiportal") carry no collision.
//   vmap4_extractor wmo.cpp:560-584                         the MODF placement: fixCoords and the world-spawn case.
//   vmap4_extractor model.cpp:47-66, 118-122, 137-178       the M2 bounding mesh (Model::open's fixCoordSystem and
//       ConvertToVMAPModel's (x, -z, y) cancel: the vmap model space is the M2's own), MDDF Scale / 1024.
//   vmap4_extractor model.cpp:181-262 Doodad::ExtractSet    the WMO's doodads of the placement's doodad set.
//   VMapManager2::convertPositionToInternalRep              (mid - x, mid - y, z): the extractor's internal space.
//   Map::isInLineOfSight                                    Maps/Map.cpp:1545-1582.
//
// Deviations (documented, not hidden):
//   - Triangles are baked into server space per ADT tile (one BIH per tile, local_collision.hpp) instead of the
//     reference's instance tree with per-model triangle trees. The ray arithmetic, the tree and the triangle test are
//     the reference's; the instancing is not. A model listed by several ADTs (a city) is baked into each of them.
//   - Doodad::ExtractSet round-trips the doodad rotation through Euler angles (toEulerAnglesXYZ, then
//     fromEulerAnglesZYX); here the composed rotation (placement * doodad quaternion) is applied directly. The set's
//     doodads are taken by index range; the reference additionally keeps only those a group references (MODR).
//   - The dynamic tree (doors and other game objects, CONFIG_CHECK_GOBJECT_LOS) is not part of this.
//   - Without the client's data (no reader, no Map.dbc directory, no ADT along the segment) every query answers
//     "unknown" and callers keep their behaviour from before this existed (the segment is clear).

#include "game/local_collision.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace wowee::game {

/// The mmaps generator's agent (tools/mmaps_generator/mmaps-config.yaml at the pin): walkableSlopeAngle 60, walkableClimb
/// 6 cells and walkableHeight 6 cells at 533.3333 / 1999 yd per cell.
inline constexpr float kLocalWalkableSlopeDegrees = 60.f;
inline constexpr float kLocalWalkableClimb = 6.f * 533.33333f / 1999.f;
inline constexpr float kLocalWalkableHeight = 6.f * 533.33333f / 1999.f;

/// PathGenerator's result kinds the straight-path fallback can answer (PathGenerator.h:46-55).
enum class LocalPathType : uint8_t {
    Normal = 0x01,       // PATHFIND_NORMAL: the straight line is walkable on the ground the client data describes
    Incomplete = 0x04,   // PATHFIND_INCOMPLETE: blocked part way; `points` ends at the last walkable sample
    NoPath = 0x08,       // PATHFIND_NOPATH: not even the first step is walkable
    NotUsingPath = 0x10, // PATHFIND_NOT_USING_PATH: no ground known (no client data) - the caller moves as before
};

struct LocalPathPoint { float x = 0, y = 0, z = 0; };
struct LocalStraightPath {
    LocalPathType type = LocalPathType::NotUsingPath;
    std::vector<LocalPathPoint> points;  // start first; ground-following samples, the end (or the last walkable one) last
};

class LocalMapCollision {
public:
    /// Reads one client file by its archive path; an empty result means the file is not there.
    using Reader = std::function<std::vector<uint8_t>(const std::string&)>;

    /// mapDirectory: Map.dbc's internal names. maxTiles bounds the baked tiles held (a tile of a city can hold a few
    /// hundred thousand triangles); maxModels bounds the per-model collision meshes kept for reuse.
    LocalMapCollision(std::unordered_map<uint32_t, std::string> mapDirectory, Reader reader, size_t maxTiles = 6,
                      size_t maxModels = 256);
    ~LocalMapCollision();
    LocalMapCollision(const LocalMapCollision&) = delete;
    LocalMapCollision& operator=(const LocalMapCollision&) = delete;

    /// StaticMapTree::getObjectHitPos's distance (server coordinates): the distance along the segment to its first
    /// static hit, or the segment's length when it is clear; nothing when no ADT the segment crosses is in the data.
    std::optional<float> firstHit(uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2,
                                  bool ignoreM2);
    /// StaticMapTree::isInLineOfSight; nothing when unknown (the caller then treats the segment as clear).
    std::optional<bool> lineOfSight(uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2,
                                    bool ignoreM2);
    /// StaticMapTree::getHeight: the first static surface below (x, y, z) within maxSearch; nothing when no model is
    /// hit or the tile is unknown.
    std::optional<float> staticFloor(uint32_t mapId, float x, float y, float z, float maxSearch);

    /// 4.1896 GameObjectDisplayInfo.dbc's model paths (field 1) by display id: the dynamic tree's models
    /// (vmap4_extractor gameobject_extract.cpp: every display with a .wmo or .m2/.mdx model; .mdl is skipped).
    void setObjectModels(std::unordered_map<uint32_t, std::string> models);
    /// 4.1896 GameObjectModel::intersectRay (Collision/Models/GameObjectModel.cpp:173-197): the segment against one game
    /// object's model at its position, turned by its orientation alone (fromEulerAnglesZYX(o, 0, 0)) and scaled. The
    /// distance to the first hit, the segment's length when clear; nothing when the display has no model in the data.
    /// An M2 display is skipped under ignoreM2 (the model is acquired with MOD_M2).
    std::optional<float> objectHit(uint32_t displayId, float x, float y, float z, float orientation, float scale,
                                   float x1, float y1, float z1, float x2, float y2, float z2, bool ignoreM2);

    /// The baked tile of the ADT <map>_<adtA>_<adtB>.adt (adtA from the server y, adtB from the server x, as
    /// map_extractor names them); nullptr when the ADT is not in the data. Exposed for the offline extractor and tests.
    std::shared_ptr<const LocalCollisionTile> tile(uint32_t mapId, uint32_t adtA, uint32_t adtB);

    size_t residentTiles() const;
    size_t residentModels() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// The ground the straight-path fallback walks on: Map::GetHeight's choice between the grid height and the static
/// floor (local_ground_height.hpp's localSelectGroundHeight), or nothing when neither is known.
using LocalPathGround = std::function<std::optional<float>(float x, float y, float z)>;
/// Whether the segment between two raised points is blocked by static geometry (nothing: unknown, taken as clear).
using LocalPathBlocked = std::function<std::optional<bool>(float x1, float y1, float z1, float x2, float y2, float z2)>;

/// 4.1894 the straight-path fallback - NOT Detour and NOT the mmaps navigation mesh. PathGenerator::BuildShortcut walks
/// the straight line; this additionally follows the ground at `step` yd samples and stops where the mmaps agent could
/// not go: a rise steeper than walkableSlopeAngle and higher than walkableClimb between two samples, a drop with no
/// ground, or static geometry between the samples raised by half the agent's height. It never routes around anything.
LocalStraightPath localStraightPath(float x1, float y1, float z1, float x2, float y2, float z2,
                                    const LocalPathGround& ground, const LocalPathBlocked& blocked, float step = 1.f);

} // namespace wowee::game
