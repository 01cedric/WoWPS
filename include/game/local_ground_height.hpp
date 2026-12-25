#pragma once
// P03 ground height: the server-side Map::GetHeight the creature ports and summons ask.
//
// Reference: AzerothCore 4e80596.
//   Map::GetHeight(x, y, z, checkVMap, maxSearchDist)   Maps/Map.cpp:1166-1198 - the grid (.map) height under z
//       within GROUND_HEIGHT_TOLERANCE, the static tree (vmap) floor searched down from z by maxSearchDist, and the
//       rule that picks one of the two.
//   GridTerrainData.h / Map.h                            INVALID_HEIGHT -100000, VMAP_INVALID_HEIGHT_VALUE -200000,
//       GROUND_HEIGHT_TOLERANCE 0.05, DEFAULT_HEIGHT_SEARCH 50.
//
// The realm has no extracted .map or vmap files. The authority (the host console) samples the two halves from what its
// client already holds: the loaded ADT terrain stands in for the grid height, the loaded WMO collision for the static
// tree. A query outside the host's loaded scene - another map, a tile not streamed in - has neither half, and the caller
// keeps the height it asked with, which is what every port did before this existed.

#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>

namespace wowee::game {

inline constexpr float kLocalInvalidHeight = -100000.0f;      // INVALID_HEIGHT
inline constexpr float kLocalGroundHeightTolerance = 0.05f;   // GROUND_HEIGHT_TOLERANCE
inline constexpr float kLocalDefaultHeightSearch = 50.0f;     // DEFAULT_HEIGHT_SEARCH

/// The two halves one query samples: the terrain height at (x, y) and the highest static-model floor at or below z
/// within the search distance. Either may be missing.
struct LocalGroundSample {
    std::optional<float> grid;
    std::optional<float> vmap;
};

/// Samples the authority's loaded scene: (mapId, x, y, z, maxSearchDist) in server coordinates.
using LocalGroundSampler = std::function<LocalGroundSample(uint32_t, float, float, float, float)>;

/// 4.1659 the authority's loaded scene as a second source for the static tree:
/// (mapId, x1, y1, z1, x2, y2, z2, ignoreM2) in server coordinates. Answers the
/// distance along the segment to its first static hit, or the segment's length
/// when nothing stands in the way (VMapManager2::getObjectHitPos's ray), or
/// nothing when the spot is outside what the host has loaded - another map, a
/// tile not streamed in, a model beyond the renderer's collision focus - and the
/// caller then treats the segment as clear, as it does without a pack.
using LocalLineOfSightSampler = std::function<std::optional<float>(uint32_t, float, float, float,
                                                                   float, float, float, bool)>;

/// 4.1896 one game object's model against a segment (GameObjectModel::intersectRay): (displayId, x, y, z, orientation,
/// scale, x1, y1, z1, x2, y2, z2) in server coordinates -> the distance to its first hit, the segment's length when it
/// misses, nothing when the display has no model in the client's data.
using LocalObjectLineOfSightSampler = std::function<std::optional<float>(uint32_t, float, float, float, float, float,
                                                                         float, float, float, float, float, float)>;

/// Map::GetHeight's choice (Map.cpp:1166-1198) between the grid height and the static-tree floor. Returns
/// kLocalInvalidHeight when neither applies.
inline float localSelectGroundHeight(float z, const LocalGroundSample& sample) {
    float mapHeight = kLocalInvalidHeight;
    // G3D::fuzzyGe(z, gridHeight - GROUND_HEIGHT_TOLERANCE): the grid surface counts only when z is not below it.
    if (sample.grid && z >= *sample.grid - kLocalGroundHeightTolerance) mapHeight = *sample.grid;
    const float vmapHeight = sample.vmap ? *sample.vmap : kLocalInvalidHeight;
    if (vmapHeight > kLocalInvalidHeight) {
        if (mapHeight > kLocalInvalidHeight) {
            // under the surface, or the vmap floor above the map height, or the vmap floor closer to z
            if (vmapHeight > mapHeight || std::fabs(mapHeight - z) > std::fabs(vmapHeight - z)) return vmapHeight;
            return mapHeight;
        }
        return vmapHeight;
    }
    return mapHeight;
}

/// The height a creature placed at (x, y, z) stands at: Map::GetHeight when the sampler knows the spot, else z.
inline float localGroundZOr(const LocalGroundSampler& sampler, uint32_t mapId, float x, float y, float z,
                            float maxSearchDist = kLocalDefaultHeightSearch) {
    if (!sampler) return z;
    const float h = localSelectGroundHeight(z, sampler(mapId, x, y, z, maxSearchDist));
    return h > kLocalInvalidHeight ? h : z;
}

} // namespace wowee::game
