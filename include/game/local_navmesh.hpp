#pragma once
// P03 pathfinding on a navigation mesh built at runtime: Recast/Detour tiles made on the device from the player's
// own client data (the ADT terrain grid, the WMO group collision and the M2 collision meshes that
// local_map_collision.hpp already reads) - no extracted .mmap/.mmtile files, nothing Blizzard-derived in this repository.
//
// Reference: AzerothCore 4e80596.
//   tools/mmaps_generator/mmaps-config.yaml + Config.cpp:143-147   the agent and the cell size: walkableSlopeAngle 60,
//       walkableHeight 6, walkableClimb 6, walkableRadius 2 (cells), verticesPerMapEdge 2000 (cs = ch = 533.33333 /
//       2000 yd), maxSimplificationError 1.8.
//   MapBuilder::getRecastConfig (MapBuilder.cpp:1060-1085)          borderSize radius + 3, maxEdgeLen tile + 1,
//       minRegionArea 60^2, mergeRegionArea 50^2, maxVertsPerPoly DT_VERTS_PER_POLYGON, detailSampleDist cs * 16,
//       detailSampleMaxError ch.
//   TileBuilder::buildMoveMapTile (MapBuilder.cpp:595-800)          the build: NAV_GROUND triangle flags,
//       rcClearUnwalkableTriangles, rasterize, the three filters, compact heightfield, erode, distance field, regions,
//       contours, poly mesh, detail mesh; poly flags = areas; dtCreateNavMeshData with the agent in world units.
//   MapBuilder::getTileBounds / buildNavMesh (MapBuilder.cpp:540-560, 920-930)   the navmesh origin (-32, -32) grids
//       in Detour's (y, z, x) order.
//   PathGenerator (Movement/MovementGenerators/PathGenerator.cpp)   CalculatePath, GetPolyByLocation (extents 3/5/3,
//       then 3/50/3), BuildPolyPath (far from poly 7 yd, the same-poly case, the prefix/suffix reuse of the old path),
//       BuildPointPath (findStraightPath or FindSmoothPath, the 74-point limit, PATHFIND_SHORT, forceDestination),
//       FindSmoothPath / GetSteerTarget / FixupCorridor (SMOOTH_PATH_STEP_SIZE 4, SMOOTH_PATH_SLOP 0.3),
//       BuildShortcut, HaveTile, SetPathLengthLimit, ShortenPathUntilDist.
//
// Deviations (documented, not hidden):
//   - Tiling: the reference builds one Detour tile per ADT (25 x 25 sub-tiles of 80 cells merged). Building a whole
//     ADT (2000 x 2000 cells) at runtime is too slow for the console, so a tile here is an eighth of an ADT edge
//     (250 x 250 cells, 66.67 yd) and is built only where a path is asked for. Cell size, agent and filters are the
//     reference's; region and contour results can differ at the smaller tile borders.
//   - 4.1899 liquids: rasterized with their areas as the reference does; UpdateFilter's "in water adds the terrain
//     under the unit" comes in as LocalNavPathOptions::sourceTerrain (LocalMapArea::navTerrainAt).
//   - No off-mesh connections, no tile overrides (mapsOverrides / tilesOverrides), no dynamic (game object) polygons.
//   - A missing tile is queued and the call answers like a map without mmaps (shortcut, PATHFIND_NOT_USING_PATH) until
//     it is built; tiles are built by pump() (synchronously with a time budget, or on one worker thread that gathers
//     the geometry and runs Recast), never inside calculatePath.
//   - NormalizePath's Unit::UpdateAllowedPositionZ is the caller's ground callback, if any.

#include "game/local_map_collision.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace wowee::game {

/// PathType (PathGenerator.h:44-56).
enum LocalNavPathType : uint32_t {
    kLocalPathBlank = 0x00,
    kLocalPathNormal = 0x01,
    kLocalPathShortcut = 0x02,
    kLocalPathIncomplete = 0x04,
    kLocalPathNoPath = 0x08,
    kLocalPathNotUsingPath = 0x10,
    kLocalPathShort = 0x20,
    kLocalPathFarFromPolyStart = 0x40,
    kLocalPathFarFromPolyEnd = 0x80,
};

/// The mmaps generator's grid and cell (PathCommon.h GRID_SIZE, Config.cpp ComputeBaseUnitDim with 2000 vertices).
inline constexpr float kLocalNavGridSize = 533.33333f;
inline constexpr float kLocalNavCellSize = kLocalNavGridSize / 2000.f;
/// This runtime's tile: an eighth of an ADT edge (250 cells).
inline constexpr int kLocalNavTilesPerGrid = 8;
inline constexpr float kLocalNavTileSize = kLocalNavGridSize / float(kLocalNavTilesPerGrid);
/// PathGenerator.h:35-39.
inline constexpr uint32_t kLocalNavMaxPathLength = 74;
inline constexpr uint32_t kLocalNavMaxPointPathLength = 74;
inline constexpr float kLocalNavSmoothStep = 4.f;
inline constexpr float kLocalNavSmoothSlop = 0.3f;

/// A box in server coordinates (x, y), inclusive.
struct LocalNavBounds { float minX = 0, minY = 0, maxX = 0, maxY = 0; };
/// Triangles in server coordinates (x, y, z per vertex), any winding (Recast reads the up side from the slope test).
struct LocalNavGeometryData {
    std::vector<float> verts;
    std::vector<int> tris;
    /// 4.1899 liquid surface triangles (indices into verts) and their area (NavTerrain: NAV_WATER 0x08, NAV_MAGMA 0x02,
    /// NAV_SLIME 0x04), rasterized after the solid filters as TileBuilder::buildMoveMapTile does.
    std::vector<int> liquidTris;
    std::vector<unsigned char> liquidAreas;
};
/// The solid geometry inside a box of a map: false when the client data does not know that spot (no ADT), which leaves
/// the tile unbuilt and the paths through it shortcuts.
using LocalNavGeometry = std::function<bool(uint32_t mapId, const LocalNavBounds& box, LocalNavGeometryData& out)>;

struct LocalNavPathOptions {
    bool forceDestination = false; // PathGenerator::CalculatePath forceDest
    bool straightPath = false;     // SetUseStraightPath: findStraightPath instead of FindSmoothPath
    float pathLengthLimit = 0;     // SetPathLengthLimit (0: MAX_POINT_PATH_LENGTH points)
    bool canFly = false;           // Creature::CanFly: a hole in the mesh gives the shortcut, not NOPATH
    bool canWalk = true;           // CreateFilter: NAV_GROUND
    bool canEnterWater = true;     // CreateFilter: NAV_WATER | NAV_MAGMA (Creature::CanEnterWater; a player always)
    /// UpdateFilter: the NavTerrain of the liquid the unit is in (IsInWater / IsUnderWater -> GetNavTerrain at its position),
    /// 0 when it is on dry ground; added to the included flags so a unit forced into water may path out through it.
    uint16_t sourceTerrain = 0;
};

struct LocalNavPath {
    uint32_t type = kLocalPathBlank;
    std::vector<LocalPathPoint> points;  // start first
    LocalPathPoint actualEnd;
    bool usable() const { return (type & (kLocalPathNormal | kLocalPathIncomplete)) && !(type & (kLocalPathNoPath | kLocalPathNotUsingPath)) && points.size() >= 2; }
};

struct LocalNavMeshStats {
    size_t residentTiles = 0;   // built tiles held (with polygons)
    size_t residentBytes = 0;   // their Detour data
    size_t emptyTiles = 0;      // built, no walkable polygon (remembered so they are not rebuilt)
    size_t unknownTiles = 0;    // no client data there
    size_t pendingTiles = 0;    // queued
    size_t builtTotal = 0;      // tiles built since start
    double lastBuildMs = 0, maxBuildMs = 0, totalBuildMs = 0;
    size_t maxTileBytes = 0;
    size_t maxTransientBytes = 0; // peak Recast working memory of one build
};

class LocalNavMesh {
public:
    /// maxTiles bounds the built tiles held per map (least recently used goes first). asyncBuild: the geometry callback
    /// and Recast run on a worker thread (the callback must then be thread-safe); the Detour mesh stays on the thread that
    /// calls pump() and calculatePath().
    explicit LocalNavMesh(LocalNavGeometry geometry, size_t maxTiles = 48, bool asyncBuild = false);
    ~LocalNavMesh();
    LocalNavMesh(const LocalNavMesh&) = delete;
    LocalNavMesh& operator=(const LocalNavMesh&) = delete;

    /// NormalizePath's Unit::UpdateAllowedPositionZ: the ground a path point is put on (nothing: keep the mesh height).
    void setGround(std::function<std::optional<float>(uint32_t mapId, float x, float y, float z)> ground);

    /// PathGenerator::CalculatePath (fresh generator, no previous path). Tiles the start or the end lie in that are not
    /// built are queued; until then the answer is the shortcut with PATHFIND_NOT_USING_PATH, as on a map without mmaps.
    LocalNavPath calculatePath(uint32_t mapId, float x, float y, float z, float destX, float destY, float destZ,
                               const LocalNavPathOptions& options = {});

    /// PathGenerator::HaveTile for a server position (queues it when missing).
    bool haveTile(uint32_t mapId, float x, float y);
    /// Queues the tiles a box covers.
    void requestTiles(uint32_t mapId, float minX, float minY, float maxX, float maxY);
    /// Builds queued tiles until budgetMs has passed (synchronous: at least one tile when any is queued; asynchronous: adds
    /// the worker's finished tile and hands it the next one - constant time). Returns tiles added.
    size_t pump(double budgetMs);
    /// Builds a tile now (tests, tools).
    bool buildTileAt(uint32_t mapId, float x, float y);

    LocalNavMeshStats stats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// The realm's view of PathGenerator: (map, start, end, options) in server coordinates.
using LocalPathSampler = std::function<LocalNavPath(uint32_t mapId, float x, float y, float z, float destX, float destY,
                                                    float destZ, const LocalNavPathOptions& options)>;

inline float localPathDist3Sqr(const LocalPathPoint& a, const LocalPathPoint& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

/// PathGenerator::ShortenPathUntilDist (PathGenerator.cpp:1139-1198): drops the path's tail inside `dist` of `target`,
/// cutting the last kept segment at that distance.
inline void localShortenPathUntilDist(std::vector<LocalPathPoint>& points, const LocalPathPoint& target, float dist) {
    if (points.size() < 2) return;
    const float distSq = dist * dist;
    if (localPathDist3Sqr(points[0], target) < distSq) return;
    if (localPathDist3Sqr(points.back(), target) >= distSq) return;
    size_t i = points.size() - 1;
    while (true) {
        if (localPathDist3Sqr(points[i - 1], target) >= distSq) break;
        // (The reference also checks line of sight to the earlier point and, with the slope check, its climb.)
        if (!--i) { points[0] = points[1]; points.resize(2); return; }
    }
    LocalPathPoint& p = points[i];
    const LocalPathPoint& q = points[i - 1];
    float dx = q.x - p.x, dy = q.y - p.y, dz = q.z - p.z;
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float move = dist - std::sqrt(localPathDist3Sqr(p, target));
    if (len > 0) { p.x += dx / len * move; p.y += dy / len * move; p.z += dz / len * move; }
    points.resize(i + 1);
}

/// The length of a point path.
inline float localPathLength(const std::vector<LocalPathPoint>& points) {
    float total = 0;
    for (size_t i = 1; i < points.size(); ++i) total += std::sqrt(localPathDist3Sqr(points[i - 1], points[i]));
    return total;
}



} // namespace wowee::game
