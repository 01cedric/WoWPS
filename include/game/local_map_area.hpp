#pragma once
// P14/P03 the realm's map data at runtime: Map::GetAreaId / GetZoneId and the grid height, read from the player's
// own client data (the MPQ archives the console extracts on first launch, or the desktop's Data directory) through the
// client's asset source - no extracted .map / vmap files.
//
// Reference: AzerothCore 4e80596.
//   Map::GetAreaId / GetZoneId / GetZoneAndAreaId   Maps/Map.cpp:1260-1312 - the vmap (WMO) area when the point is inside
//       a WMO group (WMOAreaTable by root id, name set and group id), else the grid area, else Map.dbc linked_zone; the
//       zone is the area's AreaTable.zone when set.
//   Map::GetAreaInfo                                Maps/Map.cpp:1221-1258 - no WMO area when terrain lies between the
//       point and the WMO floor (z + 2 > mapHeight > floorZ).
//   GridTerrainData::getArea / getHeightFromFloat / isHole   Grids/GridTerrainData.cpp - the 16x16 area cells and the
//       129x129 / 128x128 height grid with its four triangles per square, the 4x4 hole mask per cell.
//   map_extractor System.cpp:440-545, 1005-1013     how a tile's MCNK cells and MCVT heights become that grid, and the
//       ADT name <map>_<x>_<y>.adt for the grid file (gx = y, gy = x).
//   vmap4_extractor wmo.cpp:560-584, 198-210        the MODF placement (fixCoords, NameSet) and the MOGP header's
//       groupWMOID (the WMOAreaTable group key).
//
// Deviations (documented, not hidden):
//   - The WMO part tests the point against each WMO group's bounding box (MOGI, in the WMO's own space) instead of
//     GroupModel::IsInsideObject's downward ray through the collision mesh, and takes the highest containing box's
//     floor as the vmap floor. Doodad-set (dynamic tree) areas are not looked up.
//   - Without the client's data (no reader, no Map.dbc directory, the ADT unreadable) every query answers "unknown"
//     and callers keep their behaviour from before this existed.

#include "game/local_liquid.hpp"
#include "game/local_map_collision.hpp"
#include "game/local_navmesh.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace wowee::game {

struct LocalAreaZone {
    uint32_t zone = 0;
    uint32_t area = 0;
};

/// The realm's view of the map service: (mapId, x, y, z) in server coordinates -> zone and area, or nothing when the
/// spot is unknown (no client data, a tile that is not there).
using LocalAreaResolver = std::function<std::optional<LocalAreaZone>(uint32_t, float, float, float)>;

/// The DBC rows the lookups need, read once from the client's own Map.dbc / AreaTable.dbc / WMOAreaTable.dbc.
struct LocalMapAreaTables {
    std::unordered_map<uint32_t, uint32_t> areaZone;        // AreaTable.dbc field 2 (zone) when non-zero
    std::unordered_map<uint32_t, std::string> mapDirectory; // Map.dbc field 1 (internal name)
    std::unordered_map<uint32_t, uint32_t> mapLinkedZone;   // Map.dbc field 22 (linked_zone)
    struct WmoArea {
        int32_t rootId = 0, nameSet = 0, groupId = 0;
        uint32_t areaId = 0;
    };
    std::vector<WmoArea> wmoAreas;                          // WMOAreaTable.dbc fields 1, 2, 3 and 10
    std::unordered_map<uint32_t, std::string> objectModels; // 4.1896 GameObjectDisplayInfo.dbc field 1 by id
    std::unordered_map<uint32_t, uint8_t> liquidKind;       // 4.1899 LiquidType.dbc field 3 (0 water, 1 ocean, 2 magma, 3 slime)
    std::unordered_map<uint32_t, std::array<uint32_t, 4>> areaLiquidOverride; // P20 AreaTable.dbc fields 29-32 (LiquidTypeOverride)
};

class LocalMapArea {
public:
    /// Reads one client file by its archive path; an empty result means the file is not there.
    using Reader = std::function<std::vector<uint8_t>(const std::string&)>;

    /// maxTiles bounds the cached ADT tiles (about 140 KB each: 256 area and hole cells and the float height grid).
    /// 4.1899 asyncNavMesh: the navigation tiles' Recast work runs on a worker thread (local_navmesh.hpp).
    LocalMapArea(LocalMapAreaTables tables, Reader reader, size_t maxTiles = 24, bool asyncNavMesh = false);
    ~LocalMapArea();
    LocalMapArea(const LocalMapArea&) = delete;
    LocalMapArea& operator=(const LocalMapArea&) = delete;

    /// Map::GetAreaId; nothing when the spot is unknown.
    std::optional<uint32_t> areaId(uint32_t mapId, float x, float y, float z);
    /// Map::GetZoneAndAreaId; nothing when the spot is unknown.
    std::optional<LocalAreaZone> zoneAndArea(uint32_t mapId, float x, float y, float z);
    /// GridTerrainData::getHeight (the float grid); nothing outside the data or in a terrain hole.
    std::optional<float> gridHeight(uint32_t mapId, float x, float y);

    /// 4.1894 the static collision from the same client data (local_map_collision.hpp): StaticMapTree::getObjectHitPos's
    /// distance, isInLineOfSight and getHeight; nothing when the spot is unknown.
    std::optional<float> staticHit(uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2, bool ignoreM2);
    std::optional<bool> lineOfSight(uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2, bool ignoreM2);
    std::optional<float> staticFloor(uint32_t mapId, float x, float y, float z, float maxSearch);
    /// 4.1894 the straight-path fallback (localStraightPath, NOT a navigation mesh) on Map::GetHeight's ground: the grid
    /// height and the static floor, chosen as localSelectGroundHeight does.
    LocalStraightPath straightPath(uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2, float step = 1.f);
    LocalMapCollision& collision();

    /// 4.1899 the navigation mesh built from this data (local_navmesh.hpp): PathGenerator::CalculatePath, the shortcut
    /// with PATHFIND_NOT_USING_PATH where the tiles are not built yet or the data does not know the spot.
    LocalNavPath calculatePath(uint32_t mapId, float x, float y, float z, float destX, float destY, float destZ,
                               const LocalNavPathOptions& options = {});
    /// 4.1899 PathGenerator::GetNavTerrain: the NavTerrain of the liquid at (x, y) when z is at or below its surface
    /// (water and ocean NAV_WATER, magma and slime NAV_MAGMA as the reference maps them), 0 on dry ground or unknown.
    uint16_t navTerrainAt(uint32_t mapId, float x, float y, float z);
    /// P20 Map::GetFullTerrainStatusForPosition's liquid (local_liquid.hpp): the WMO group's own liquid (MLIQ) over the
    /// vmap floor, then GridTerrainData::GetLiquidData from the ADT's first MH2O instance per cell with the cell's type
    /// flags; NO_WATER on dry ground or where the data does not know the spot.
    LocalLiquidData liquidData(uint32_t mapId, float x, float y, float z, float collisionHeight);
    /// Builds queued navigation tiles for up to budgetMs (call once per realm tick).
    size_t pumpNavMesh(double budgetMs);
    LocalNavMesh& navMesh();
    /// The solid geometry of a box for the navigation tiles: the ADT terrain grid (GridTerrainData's 129 x 129 and
    /// 128 x 128 heights, four triangles per square, holes left out) and the static collision triangles (WMO groups,
    /// M2 meshes) of the ADTs the box touches. 4.1899 and the liquid surfaces with their NAV_WATER / NAV_MAGMA /
    /// NAV_SLIME areas, per square as TerrainBuilder::loadMap keeps them (dark water drops both, the higher of terrain
    /// and liquid wins). False when no ADT there is in the data.
    bool navGeometry(uint32_t mapId, const LocalNavBounds& box, LocalNavGeometryData& out);

    size_t residentTiles() const;
    size_t residentBytes() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// The tables from the three DBCs' raw rows (field accessors over the client's DBC loader), shared by the console and the
/// desktop wiring. Each getter returns false when the DBC is missing.
struct LocalMapAreaDbcRows {
    std::function<uint32_t()> mapRows, areaRows, wmoAreaRows;
    std::function<uint32_t(uint32_t row, uint32_t field)> mapU32, areaU32, wmoAreaU32;
    std::function<std::string(uint32_t row, uint32_t field)> mapString;
    std::function<uint32_t()> objectDisplayRows;                                  // 4.1896 GameObjectDisplayInfo.dbc
    std::function<uint32_t(uint32_t row, uint32_t field)> objectDisplayU32;
    std::function<std::string(uint32_t row, uint32_t field)> objectDisplayString;
    std::function<uint32_t()> liquidTypeRows;                                     // 4.1899 LiquidType.dbc
    std::function<uint32_t(uint32_t row, uint32_t field)> liquidTypeU32;
};
LocalMapAreaTables localMapAreaTablesFromDbc(const LocalMapAreaDbcRows& rows);

} // namespace wowee::game
