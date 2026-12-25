// 4.1863 LocalMapArea (include/game/local_map_area.hpp) against a synthetic ADT tile built here: area, zone and grid
// height in AzerothCore's cell order, the hole mask, and "unknown" without the client's data.
#include "game/local_map_area.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <chrono>
#include <thread>

namespace {
using wowee::game::LocalMapArea;
using wowee::game::LocalMapAreaTables;

int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
void put32(std::vector<uint8_t>& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
void putF(std::vector<uint8_t>& b, float f) { uint32_t v; std::memcpy(&v, &f, 4); put32(b, v); }
void set32(std::vector<uint8_t>& b, size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) b[o + size_t(i)] = uint8_t(v >> (8 * i)); }
void setF(std::vector<uint8_t>& b, size_t o, float f) { uint32_t v; std::memcpy(&v, &f, 4); set32(b, o, v); }

/// One ADT: MVER, then 256 MCNK chunks (128-byte header + an MCVT sub-chunk at ofsHeight). Every cell has area 7, base
/// height 10 and MCVT 5 (so height 15); cell (indexY 13, indexX 13) has area 200, and cell (13, 12) is all holes.
std::vector<uint8_t> makeAdt() {
    std::vector<uint8_t> f;
    put32(f, 0x4D564552u); put32(f, 4); put32(f, 18);
    for (uint32_t iy = 0; iy < 16; ++iy)
        for (uint32_t ix = 0; ix < 16; ++ix) {
            std::vector<uint8_t> c(128, 0);
            set32(c, 4, ix);
            set32(c, 8, iy);
            set32(c, 20, 128);  // ofsHeight
            set32(c, 52, (iy == 13 && ix == 13) ? 200u : 7u);
            if (iy == 13 && ix == 12) { c[60] = 0xFF; c[61] = 0xFF; }
            setF(c, 112, 10.f);
            put32(c, 0x4D435654u); put32(c, 580);
            for (int i = 0; i < 145; ++i) putF(c, 5.f);
            put32(c, 0); put32(c, 0);  // slack the loader's bound asks for
            put32(f, 0x4D434E4Bu); put32(f, uint32_t(c.size()));
            f.insert(f.end(), c.begin(), c.end());
        }
    return f;
}

/// 4.1899 an MH2O chunk with one liquid layer over cell (indexY 13, indexX 10): the whole cell (x 0, y 0, 8 x 8 tiles), the
/// given LiquidType id, every vertex at `level`, no existence bitmap (all tiles), no attributes.
std::vector<uint8_t> makeMh2o(uint16_t liquidType, float level, size_t cell = 13 * 16 + 10) {
    std::vector<uint8_t> d(256 * 12, 0);
    const size_t instance = d.size();
    const size_t vertices = instance + 24;
    set32(d, cell * 12, uint32_t(instance));
    set32(d, cell * 12 + 4, 1);
    d.resize(vertices + 81 * 4, 0);
    d[instance] = uint8_t(liquidType); d[instance + 1] = uint8_t(liquidType >> 8);
    d[instance + 2] = 0; d[instance + 3] = 0;  // LVF 0: heights
    setF(d, instance + 4, level); setF(d, instance + 8, level);
    d[instance + 12] = 0; d[instance + 13] = 0; d[instance + 14] = 8; d[instance + 15] = 8;
    set32(d, instance + 16, 0);
    set32(d, instance + 20, uint32_t(vertices));
    for (int i = 0; i < 81; ++i) setF(d, vertices + size_t(i) * 4, level);
    std::vector<uint8_t> chunk;
    put32(chunk, 0x4D48324Fu); put32(chunk, uint32_t(d.size()));
    chunk.insert(chunk.end(), d.begin(), d.end());
    return chunk;
}

void put16(std::vector<uint8_t>& b, uint16_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); }
void chunk(std::vector<uint8_t>& f, uint32_t magic, const std::vector<uint8_t>& payload) {
    put32(f, magic); put32(f, uint32_t(payload.size()));
    f.insert(f.end(), payload.begin(), payload.end());
}

/// P20 a fountain WMO for the vmap liquid (Map::GetFullTerrainStatusForPosition): the root (MOHD with the flag 4 -
/// LiquidType.dbc ids -, MOGN, MOGI with one group) and its group: a collision floor at local z 16 over local x, y in
/// [-10, 10], MOGP flags `mogpFlags`, groupLiquid 1 (WMOGroup::GetLiquidTypeId: 13), and an MLIQ of 4 x 4 tiles from
/// the corner (-10, -10) at height 18 with the tile (0, 2) unused (0x0F), and a ceiling at 24.
std::vector<uint8_t> fountainRoot() {
    std::vector<uint8_t> f;
    std::vector<uint8_t> ver; put32(ver, 17); chunk(f, 0x4D564552u, ver);
    std::vector<uint8_t> mohd;
    put32(mohd, 0); put32(mohd, 1); for (int i = 0; i < 5; ++i) put32(mohd, 0); put32(mohd, 0); put32(mohd, 77);
    for (int i = 0; i < 6; ++i) putF(mohd, 0.f);
    put32(mohd, 4);
    chunk(f, 0x4D4F4844u, mohd);
    std::vector<uint8_t> mogn{'g', 0};
    chunk(f, 0x4D4F474Eu, mogn);
    std::vector<uint8_t> mogi; put32(mogi, 0); putF(mogi, -10.f); putF(mogi, -10.f); putF(mogi, 14.f);
    putF(mogi, 10.f); putF(mogi, 10.f); putF(mogi, 25.f); put32(mogi, 0);
    chunk(f, 0x4D4F4749u, mogi);
    return f;
}
std::vector<uint8_t> fountainGroup(uint32_t mogpFlags) {
    std::vector<uint8_t> inner(0x44, 0);
    set32(inner, 8, mogpFlags);
    setF(inner, 12, -10.f); setF(inner, 16, -10.f); setF(inner, 20, 14.f);
    setF(inner, 24, 10.f); setF(inner, 28, 10.f); setF(inner, 32, 25.f);
    set32(inner, 52, 1);   // groupLiquid
    set32(inner, 56, 9);   // groupWMOID
    // The floor at 16 and a ceiling at 24 (the mesh's top above the point: GroupModel::IsInsideObject's INSIDE arm).
    std::vector<uint8_t> mopy{0x08, 0, 0x08, 0, 0x08, 0, 0x08, 0}, movi, movt;
    for (const uint16_t i : {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7}) put16(movi, i);
    for (const float v : {-10.f, -10.f, 16.f, 10.f, -10.f, 16.f, 10.f, 10.f, 16.f, -10.f, 10.f, 16.f,
                          -10.f, -10.f, 24.f, 10.f, -10.f, 24.f, 10.f, 10.f, 24.f, -10.f, 10.f, 24.f}) putF(movt, v);
    chunk(inner, 0x4D4F5059u, mopy);
    chunk(inner, 0x4D4F5649u, movi);
    chunk(inner, 0x4D4F5654u, movt);
    std::vector<uint8_t> mliq;
    put32(mliq, 5); put32(mliq, 5); put32(mliq, 4); put32(mliq, 4);
    putF(mliq, -10.f); putF(mliq, -10.f); putF(mliq, 0.f); put16(mliq, 0);
    for (int i = 0; i < 25; ++i) { put16(mliq, 0); put16(mliq, 0); putF(mliq, 18.f); }
    for (int i = 0; i < 16; ++i) mliq.push_back(i == 0 + 2 * 4 ? 0x0F : 0x00);  // tile (tx 0, ty 2)
    chunk(inner, 0x4D4C4951u, mliq);
    std::vector<uint8_t> f;
    std::vector<uint8_t> ver; put32(ver, 17); chunk(f, 0x4D564552u, ver);
    chunk(f, 0x4D4F4750u, inner);
    return f;
}
/// The fountain placed at ADT (mid - 100, 0, mid - 100): internal origin (mid - 100, mid - 100, 0), so server =
/// (100 - local.x, 100 - local.y, local.z); its MODF box covers server x, y 90..110, z 0..30.
std::vector<uint8_t> fountainAdt() {
    constexpr float kMid = 32.f * 533.33333f;
    auto f = makeAdt();
    chunk(f, 0x4D574D4Fu, {'W', '\\', 'F', 'O', 'U', 'N', 'T', 'A', 'I', 'N', '.', 'W', 'M', 'O', 0});
    std::vector<uint8_t> modf; put32(modf, 0); put32(modf, 3); putF(modf, kMid - 100.f); putF(modf, 0.f); putF(modf, kMid - 100.f);
    for (int i = 0; i < 3; ++i) putF(modf, 0.f);
    putF(modf, kMid - 110.f); putF(modf, 0.f); putF(modf, kMid - 110.f); putF(modf, kMid - 90.f); putF(modf, 30.f); putF(modf, kMid - 90.f);
    put16(modf, 0); put16(modf, 0); put16(modf, 0); put16(modf, 1024);
    chunk(f, 0x4D4F4446u, modf);
    return f;
}

LocalMapAreaTables tables() {
    LocalMapAreaTables t;
    t.mapDirectory[0] = "Test";
    t.areaZone[200] = 100;
    return t;
}
} // namespace

int main() {
    std::map<std::string, std::vector<uint8_t>> files;
    // World (100, 100): ComputeGridCoord gx = gy = int(32 - 100 / 533.33) = 31 -> Test_31_31.adt; cell lx = ly = 13.
    files["World\\Maps\\Test\\Test_31_31.adt"] = makeAdt();
    const auto reader = [&](const std::string& path) {
        const auto it = files.find(path);
        return it == files.end() ? std::vector<uint8_t>{} : it->second;
    };

    LocalMapArea service(tables(), reader, 4);
    const auto az = service.zoneAndArea(0, 100.f, 100.f, 15.f);
    check(az && az->area == 200 && az->zone == 100, "area 200 in cell (13,13) with its AreaTable zone 100");
    // 100 + 33.333 (one cell) further on x moves lx down by one: cell (12, 13), area 7, no zone row -> zone 7.
    const auto other = service.zoneAndArea(0, 100.f + 533.33333f / 16.f, 100.f, 15.f);
    check(other && other->area == 7 && other->zone == 7, "a neighbouring cell's area 7, its own zone");
    const auto h = service.gridHeight(0, 100.f, 100.f);
    check(h && std::fabs(*h - 15.f) < 1e-3f, "grid height base 10 + MCVT 5");
    // Cell (13, 12): y one cell further.
    check(!service.gridHeight(0, 100.f, 100.f + 533.33333f / 16.f), "no height in a terrain hole");
    check(service.residentTiles() == 1 && service.residentBytes() > 100000, "one resident tile, its float grid counted");

    // 4.1899 the navigation tiles from the same data: the terrain grid with the hole cell (13, 12) left out
    // (x in (66.67, 100], y in (100, 133.33]); a path across it goes around.
    {
        wowee::game::LocalNavGeometryData hole;
        check(!service.navGeometry(0, {75.f, 110.f, 90.f, 125.f}, hole), "no terrain triangles inside the hole cell");
        wowee::game::LocalNavGeometryData flat;
        check(service.navGeometry(0, {0.f, 0.f, 60.f, 60.f}, flat) && flat.tris.size() / 3 > 300, "terrain triangles for a box");
        wowee::game::LocalNavGeometryData none;
        check(!service.navGeometry(0, {3000.f, 3000.f, 3050.f, 3050.f}, none), "no navigation geometry where the tile is not in the data");
        auto first = service.calculatePath(0, 83.f, 85.f, 15.f, 83.f, 150.f, 15.f);
        check((first.type & wowee::game::kLocalPathNotUsingPath) != 0, "path before the tiles are built: the shortcut");
        while (service.pumpNavMesh(1000.0)) {}
        auto path = service.calculatePath(0, 83.f, 85.f, 15.f, 83.f, 150.f, 15.f);
        bool crosses = false;
        for (const auto& p : path.points) if (p.x > 68.f && p.x < 98.f && p.y > 102.f && p.y < 131.f) crosses = true;
        std::printf("nav path type=0x%x points=%zu length=%.1f\n", path.type, path.points.size(), wowee::game::localPathLength(path.points));
        check(path.type == wowee::game::kLocalPathNormal && path.usable() && !crosses && wowee::game::localPathLength(path.points) > 70.f,
              "the navigation path goes around the terrain hole");
        const auto st = service.navMesh().stats();
        std::printf("nav tiles resident=%zu bytes=%zu maxTile=%zu maxTransient=%zu avgMs=%.1f maxMs=%.1f\n", st.residentTiles,
                    st.residentBytes, st.maxTileBytes, st.maxTransientBytes, st.totalBuildMs / double(st.builtTotal ? st.builtTotal : 1), st.maxBuildMs);
    }

    // 4.1899 the same with the worker gathering the geometry and running Recast: pump() only adds finished tiles.
    {
        LocalMapArea async(tables(), reader, 4, true);
        async.calculatePath(0, 83.f, 85.f, 15.f, 83.f, 150.f, 15.f);
        wowee::game::LocalNavPath path;
        for (int i = 0; i < 3000 && !path.usable(); ++i) {
            async.pumpNavMesh(1.0);
            path = async.calculatePath(0, 83.f, 85.f, 15.f, 83.f, 150.f, 15.f);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        check(path.type == wowee::game::kLocalPathNormal && path.usable(), "asynchronous navigation tiles answer the same path");
    }

    // 4.1899 liquid: water (LiquidType 1) at 16 over cell (13, 10) - x in (66.67, 100], y in (166.67, 200] - above the
    // terrain at 15, so the terrain there leaves the mesh and the water surface is NAV_WATER; magma alike reads NAV_MAGMA.
    {
        auto wet = files;
        wet["World\\Maps\\Test\\Test_31_31.adt"] = makeAdt();
        const auto mh2o = makeMh2o(1, 16.f);
        wet["World\\Maps\\Test\\Test_31_31.adt"].insert(wet["World\\Maps\\Test\\Test_31_31.adt"].end(), mh2o.begin(), mh2o.end());
        const auto wetReader = [&](const std::string& path) {
            const auto it = wet.find(path);
            return it == wet.end() ? std::vector<uint8_t>{} : it->second;
        };
        LocalMapArea lake(tables(), wetReader, 4);
        check(lake.navTerrainAt(0, 83.f, 183.f, 15.5f) == 0x08, "in the water: NAV_WATER (GetNavTerrain)");
        check(lake.navTerrainAt(0, 83.f, 183.f, 17.f) == 0, "above the surface: dry");
        check(lake.navTerrainAt(0, 83.f, 150.f, 15.f) == 0, "beside the water: dry");
        // P20 GridTerrainData::GetLiquidData: the level 16 over the ground 15, the status by the depth below the surface.
        {
            using namespace wowee::game;
            constexpr float kLocalCollisionHeight = 2.03128f; // DEFAULT_COLLISION_HEIGHT (local_line_of_sight.hpp)
            const auto in = lake.liquidData(0, 83.f, 183.f, 15.5f, kLocalCollisionHeight);
            check(in.status == kLocalLiquidInWater && in.level == 16.f && std::abs(in.depthLevel - 15.f) < 1e-3f && in.kind == 1,
                  "liquid data: in water, its level and the ground under it");
            check(!localLiquidSwim(in, 15.5f, kLocalCollisionHeight), "one yard of water: wading, no swim");
            check(lake.liquidData(0, 83.f, 183.f, 16.05f, kLocalCollisionHeight).status == kLocalLiquidWaterWalk, "at the surface: water walk");
            check(lake.liquidData(0, 83.f, 183.f, 17.f, kLocalCollisionHeight).status == kLocalLiquidAboveWater, "above it: above water");
            check(lake.liquidData(0, 83.f, 183.f, 14.f, kLocalCollisionHeight).status == kLocalLiquidNoWater, "under the ground: none");
            check(lake.liquidData(0, 83.f, 150.f, 15.f, kLocalCollisionHeight).status == kLocalLiquidNoWater, "beside the water: none");
            check(lake.liquidData(0, 83.f, 183.f, 15.5f, 0.3f).status == kLocalLiquidUnderWater, "a short body under the surface");
            // P20 the cell's type flags and entry (GridTerrainData::GetLiquidData: liquid_flags / liquid_entry).
            check(in.flags == kLocalLiquidTypeWater && in.entry == 1, "liquid data: the cell's MAP_LIQUID_TYPE_WATER and entry 1");
        }
        wowee::game::LocalNavGeometryData geo;
        check(lake.navGeometry(0, {75.f, 175.f, 90.f, 190.f}, geo) && geo.tris.empty() && !geo.liquidTris.empty() &&
              geo.liquidAreas.front() == 0x08, "the water cell: liquid triangles only, NAV_WATER");
        lake.calculatePath(0, 83.f, 150.f, 15.f, 83.f, 215.f, 15.f);
        while (lake.pumpNavMesh(1000.0)) {}
        auto swim = lake.calculatePath(0, 83.f, 150.f, 15.f, 83.f, 215.f, 15.f);
        wowee::game::LocalNavPathOptions dry; dry.canEnterWater = false;
        auto walk = lake.calculatePath(0, 83.f, 150.f, 15.f, 83.f, 215.f, 15.f, dry);
        std::printf("lake: swim type=0x%x length=%.1f, walk type=0x%x length=%.1f\n", swim.type, wowee::game::localPathLength(swim.points),
                    walk.type, wowee::game::localPathLength(walk.points));
        check(swim.type == wowee::game::kLocalPathNormal && wowee::game::localPathLength(swim.points) < 75.f, "a swimmer crosses the water cell");
        bool walkedWater = false;
        for (const auto& p : walk.points) if (p.x > 68.f && p.x < 98.f && p.y > 168.f && p.y < 198.f) walkedWater = true;
        check(walk.usable() && !walkedWater, "a walker goes around it");
        wet["World\\Maps\\Test\\Test_31_31.adt"] = makeAdt();
        const auto lava = makeMh2o(3, 16.f);
        wet["World\\Maps\\Test\\Test_31_31.adt"].insert(wet["World\\Maps\\Test\\Test_31_31.adt"].end(), lava.begin(), lava.end());
        LocalMapArea fire(tables(), wetReader, 4);
        check(fire.navTerrainAt(0, 83.f, 183.f, 15.5f) == 0x02, "magma: NAV_MAGMA");
    }

    // P20 the vmap's liquid (Map::GetFullTerrainStatusForPosition): a WMO group's MLIQ over its collision floor.
    {
        using namespace wowee::game;
        constexpr float kCollision = 2.03128f;
        for (const uint32_t interior : {0u, 0x2000u}) {
            std::map<std::string, std::vector<uint8_t>> fountain;
            fountain["World\\Maps\\Test\\Test_31_31.adt"] = fountainAdt();
            fountain["W\\FOUNTAIN.WMO"] = fountainRoot();
            fountain["W\\FOUNTAIN_000.WMO"] = fountainGroup(0x8u | interior);
            const auto fr = [&](const std::string& path) {
                const auto it = fountain.find(path);
                return it == fountain.end() ? std::vector<uint8_t>{} : it->second;
            };
            auto withTypes = tables();
            withTypes.liquidKind[13] = 0;  // WMO Water: Type 0
            LocalMapArea city(withTypes, fr, 4);
            const auto in = city.liquidData(0, 100.f, 100.f, 17.f, kCollision);
            check(in.status == kLocalLiquidInWater && std::fabs(in.level - 18.f) < 1e-3f && std::fabs(in.depthLevel - 16.f) < 0.01f &&
                  in.entry == 13 && in.flags == kLocalLiquidTypeWater, "fountain: in its water over the WMO floor (MLIQ level 18, type 13)");
            check(city.liquidData(0, 100.f, 100.f, 21.f, kCollision).status == kLocalLiquidAboveWater, "fountain: above its surface");
            check(city.liquidData(0, 100.f, 100.f, 16.5f, 0.3f).status == kLocalLiquidUnderWater, "fountain: a short body under it");
            check(city.liquidData(0, 108.f, 100.f, 17.f, kCollision).status == kLocalLiquidNoWater, "fountain: an unused MLIQ tile (0x0F)");
            check(city.liquidData(0, 100.f, 100.f, 15.5f, kCollision).status == kLocalLiquidNoWater, "fountain: under its floor, none");
            check(city.liquidData(0, 120.f, 100.f, 17.f, kCollision).status == kLocalLiquidNoWater, "fountain: beside the WMO, none");
            check(localLiquidSwim(in, 17.f, kCollision) == (17.f - 16.f > kCollision * 0.75f), "fountain: Creature::UpdateMovementFlags' swim test");
            // The ADT's own water at 17.5 over the same cell (13, 13): above the WMO floor it wins, unless the group is a
            // WMO interior (MOGP 0x2000: no grid liquid).
            fountain["World\\Maps\\Test\\Test_31_31.adt"] = fountainAdt();
            const auto pool = makeMh2o(1, 17.5f, 13 * 16 + 13);
            fountain["World\\Maps\\Test\\Test_31_31.adt"].insert(fountain["World\\Maps\\Test\\Test_31_31.adt"].end(), pool.begin(), pool.end());
            LocalMapArea both(withTypes, fr, 4);
            const auto mixed = both.liquidData(0, 100.f, 100.f, 17.f, kCollision);
            check(interior ? (std::fabs(mixed.level - 18.f) < 1e-3f && mixed.entry == 13) : (std::fabs(mixed.level - 17.5f) < 1e-3f && mixed.entry == 1),
                  interior ? "a WMO interior keeps its own liquid over the grid's" : "the grid liquid above the WMO floor replaces the WMO's");
        }
    }

    check(!service.zoneAndArea(0, 3000.f, 3000.f, 0.f), "unknown where the tile is not in the data");
    check(!service.zoneAndArea(1, 100.f, 100.f, 0.f), "unknown on a map without a Map.dbc directory");
    LocalMapArea noData(tables(), {}, 4);
    check(!noData.zoneAndArea(0, 100.f, 100.f, 15.f) && !noData.gridHeight(0, 100.f, 100.f), "unknown without a reader");
    LocalMapArea emptyReader(tables(), [](const std::string&) { return std::vector<uint8_t>{}; }, 4);
    check(!emptyReader.zoneAndArea(0, 100.f, 100.f, 15.f), "unknown when the client data has no files");

    // Linked zone: a map whose terrain cell carries area 0 answers its Map.dbc linked_zone.
    auto withLinked = tables();
    withLinked.mapLinkedZone[0] = 555;
    files["World\\Maps\\Test\\Test_30_30.adt"] = [] {
        auto f = makeAdt();
        for (size_t o = 12; o + 8 <= f.size();) {  // zero every cell's area
            uint32_t size; std::memcpy(&size, &f[o + 4], 4);
            set32(f, o + 8 + 52, 0);
            o += 8 + size;
        }
        return f;
    }();
    LocalMapArea linked(withLinked, reader, 4);
    const auto lz = linked.zoneAndArea(0, 100.f + 533.33333f, 100.f + 533.33333f, 15.f);
    check(lz && lz->area == 555, "area 0 falls back to Map.dbc linked_zone");

    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
