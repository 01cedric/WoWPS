// 4.1894 LocalMapCollision (include/game/local_map_collision.hpp) and LocalMapArea's static-collision queries against
// synthetic client files built here (an ADT with a WMO and an M2 placement, the WMO root and group files, an M2 with a
// bounding mesh) - no Blizzard data. Also the straight-path fallback (localStraightPath) on synthetic ground.
#include "game/local_map_area.hpp"
#include "game/local_map_collision.hpp"
#include "game/local_line_of_sight.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {
using namespace wowee::game;

int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
constexpr float kMid = 32.f * 533.33333f;
using Bytes = std::vector<uint8_t>;
void put32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
void put16(Bytes& b, uint16_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); }
void putF(Bytes& b, float f) { uint32_t v; std::memcpy(&v, &f, 4); put32(b, v); }
void set32(Bytes& b, size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) b[o + size_t(i)] = uint8_t(v >> (8 * i)); }
void chunk(Bytes& f, uint32_t magic, const Bytes& payload) {
    put32(f, magic); put32(f, uint32_t(payload.size()));
    f.insert(f.end(), payload.begin(), payload.end());
}
Bytes names(std::initializer_list<const char*> list) {
    Bytes b;
    for (const char* n : list) { b.insert(b.end(), n, n + std::strlen(n)); b.push_back(0); }
    return b;
}

struct V { float x, y, z; };
/// One WMO group file: MVER, MOGP (0x44-byte header with the flags, then MOPY / MOVI / MOVT).
Bytes group(uint32_t flags, const std::vector<V>& verts, const std::vector<uint16_t>& tris, const std::vector<uint8_t>& mopyFlags,
            const std::vector<uint8_t>& materials) {
    Bytes inner(0x44, 0);
    set32(inner, 8, flags);
    Bytes mopy, movi, movt;
    for (size_t i = 0; i < mopyFlags.size(); ++i) { mopy.push_back(mopyFlags[i]); mopy.push_back(materials[i]); }
    for (auto t : tris) put16(movi, t);
    for (const auto& v : verts) { putF(movt, v.x); putF(movt, v.y); putF(movt, v.z); }
    chunk(inner, 0x4D4F5059u, mopy);
    chunk(inner, 0x4D4F5649u, movi);
    chunk(inner, 0x4D4F5654u, movt);
    Bytes f;
    Bytes ver; put32(ver, 17); chunk(f, 0x4D564552u, ver);
    chunk(f, 0x4D4F4750u, inner);
    return f;
}

/// A quad (two triangles) through four corners.
void quad(std::vector<V>& verts, std::vector<uint16_t>& tris, V a, V b, V c, V d) {
    const uint16_t base = uint16_t(verts.size());
    verts.insert(verts.end(), {a, b, c, d});
    tris.insert(tris.end(), {base, uint16_t(base + 1), uint16_t(base + 2), base, uint16_t(base + 2), uint16_t(base + 3)});
}

/// The WMO root: MVER, MOHD (3 groups, 1 doodad set), MODN, MODD (one doodad), MODS.
Bytes wmoRoot() {
    Bytes f;
    Bytes ver; put32(ver, 17); chunk(f, 0x4D564552u, ver);
    Bytes mohd; put32(mohd, 0); put32(mohd, 3); put32(mohd, 0); put32(mohd, 0); put32(mohd, 1); put32(mohd, 1); put32(mohd, 2);
    put32(mohd, 0); put32(mohd, 1); for (int i = 0; i < 6; ++i) putF(mohd, 0.f); put32(mohd, 0);
    chunk(f, 0x4D4F4844u, mohd);
    chunk(f, 0x4D4F444Eu, names({"M\\BOX.MDX"}));
    // MODD: the box doodad at WMO-local (0, -40, 0), identity quaternion, scale 1. With the placement below it stands
    // at server y = 140 (server = (100 - local.x, 100 - local.y, local.z)).
    Bytes modd; put32(modd, 0); putF(modd, 0.f); putF(modd, -40.f); putF(modd, 0.f);
    putF(modd, 0.f); putF(modd, 0.f); putF(modd, 0.f); putF(modd, 1.f); putF(modd, 1.f); put32(modd, 0);
    chunk(f, 0x4D4F4444u, modd);
    // MODS: set 0 empty, set 1 holds the doodad.
    Bytes mods;
    for (int s = 0; s < 2; ++s) { for (int i = 0; i < 20; ++i) mods.push_back(0); put32(mods, s ? 0 : 0); put32(mods, s ? 1 : 0); put32(mods, 0); }
    chunk(f, 0x4D4F4453u, mods);
    return f;
}

/// An M2 (version 264) whose bounding mesh is a quad on its own x = 0 plane: y in [-5, 5], z (up) in [0, 30].
Bytes m2Box() {
    Bytes f(0x200, 0);
    std::memcpy(f.data(), "MD20", 4);
    set32(f, 4, 264);
    std::vector<V> verts{{0, -5, 0}, {0, 5, 0}, {0, 5, 30}, {0, -5, 30}};
    std::vector<uint16_t> tris{0, 1, 2, 0, 2, 3};
    const size_t ofsT = f.size();
    for (auto t : tris) put16(f, t);
    const size_t ofsV = f.size();
    for (const auto& v : verts) { putF(f, v.x); putF(f, v.y); putF(f, v.z); }
    set32(f, 0xD8, uint32_t(tris.size())); set32(f, 0xDC, uint32_t(ofsT));
    set32(f, 0xE0, uint32_t(verts.size())); set32(f, 0xE4, uint32_t(ofsV));
    return f;
}

/// The ADT Test_31_31 (server x, y around 100): MVER, MMDX/MWMO names, one MDDF and one MODF.
Bytes adt() {
    Bytes f;
    Bytes ver; put32(ver, 18); chunk(f, 0x4D564552u, ver);
    chunk(f, 0x4D4D4458u, names({"M\\BOX.MDX"}));
    chunk(f, 0x4D574D4Fu, names({"W\\WALL.WMO"}));
    // MDDF: the box at ADT (x = mid - 120, y = 0, z = mid - 100): internal origin (mid - 100, mid - 120, 0), so its plane
    // stands at server x = 100 for server y in [115, 125], z in [0, 30].
    Bytes mddf; put32(mddf, 0); put32(mddf, 1); putF(mddf, kMid - 120.f); putF(mddf, 0.f); putF(mddf, kMid - 100.f);
    putF(mddf, 0.f); putF(mddf, 0.f); putF(mddf, 0.f); put16(mddf, 1024); put16(mddf, 0);
    chunk(f, 0x4D444446u, mddf);
    // MODF: the WMO at ADT (mid - 100, 0, mid - 100): internal origin (mid - 100, mid - 100, 0), so
    // server = (100 - local.x, 100 - local.y, local.z). Doodad set 1.
    Bytes modf; put32(modf, 0); put32(modf, 2); putF(modf, kMid - 100.f); putF(modf, 0.f); putF(modf, kMid - 100.f);
    for (int i = 0; i < 3; ++i) putF(modf, 0.f);
    for (int i = 0; i < 6; ++i) putF(modf, 0.f);
    put16(modf, 0); put16(modf, 1); put16(modf, 0); put16(modf, 1024);
    chunk(f, 0x4D4F4446u, modf);
    return f;
}
} // namespace

int main() {
    std::map<std::string, Bytes> files;
    files["World\\Maps\\Test\\Test_31_31.adt"] = adt();
    files["W\\WALL.WMO"] = wmoRoot();
    {
        // Group 0: a collision wall at server x = 100 (local x = 0, local y in [-10, 10] -> server y 90..110, z 0..30), a
        // render+detail wall at server x = 103 (no collision), and a collision-only (material 0xFF) floor at z = 5 over
        // server x 80..90 (local x 10..20), y 90..110.
        std::vector<V> v; std::vector<uint16_t> t;
        quad(v, t, {0, -10, 0}, {0, 10, 0}, {0, 10, 30}, {0, -10, 30});
        quad(v, t, {-3, -10, 0}, {-3, 10, 0}, {-3, 10, 30}, {-3, -10, 30});
        quad(v, t, {10, -10, 5}, {20, -10, 5}, {20, 10, 5}, {10, 10, 5});
        files["W\\WALL_000.WMO"] = group(0, v, t, {0x08, 0x08, 0x24, 0x24, 0x00, 0x00}, {0, 0, 0, 0, 0xFF, 0xFF});
        // Group 1: an antiportal (MOGP flag 0x4000000) at server x = 107 - no collision.
        std::vector<V> v1; std::vector<uint16_t> t1;
        quad(v1, t1, {-7, -10, 0}, {-7, 10, 0}, {-7, 10, 30}, {-7, -10, 30});
        files["W\\WALL_001.WMO"] = group(0x4000000u, v1, t1, {0x08, 0x08}, {0, 0});
        // Group 2: an unreachable group (0x80) at server x = 109 - no collision either.
        std::vector<V> v2; std::vector<uint16_t> t2;
        quad(v2, t2, {-9, -10, 0}, {-9, 10, 0}, {-9, 10, 30}, {-9, -10, 30});
        files["W\\WALL_002.WMO"] = group(0x80u, v2, t2, {0x08, 0x08}, {0, 0});
    }
    files["M\\BOX.m2"] = m2Box();  // modelPathToM2 keeps the stem's case and writes ".m2"
    size_t reads = 0;
    const auto reader = [&](const std::string& path) {
        ++reads;
        const auto it = files.find(path);
        return it == files.end() ? Bytes{} : it->second;
    };

    LocalMapCollision c({{0u, std::string("Test")}}, reader, 4, 16);
    const auto hit = c.firstHit(0, 95.f, 100.f, 15.f, 105.f, 100.f, 15.f, false);
    check(hit && std::fabs(*hit - 5.f) < 1e-3f, "the WMO's collision wall at server x = 100 is hit after 5 yd");
    check(c.lineOfSight(0, 95.f, 100.f, 15.f, 105.f, 100.f, 15.f, true) == std::optional<bool>(false),
          "a WMO wall blocks the line of sight also under ModelIgnoreFlags::M2");
    check(c.lineOfSight(0, 95.f, 100.f, 15.f, 95.f, 108.f, 15.f, false) == std::optional<bool>(true),
          "a segment beside the wall is in sight");
    check(c.lineOfSight(0, 101.f, 100.f, 15.f, 112.f, 100.f, 15.f, false) == std::optional<bool>(true),
          "render+detail faces, an antiportal group and an unreachable group carry no collision (wmo.cpp:404-407, ShouldSkip)");
    check(c.lineOfSight(0, 101.f, 100.f, 31.f, 95.f, 100.f, 31.f, false) == std::optional<bool>(true),
          "a segment over the wall's top is in sight");
    // The ADT's M2 box: server x = 100, y 115..125.
    check(c.lineOfSight(0, 95.f, 120.f, 15.f, 105.f, 120.f, 15.f, false) == std::optional<bool>(false),
          "the M2 bounding mesh blocks under ModelIgnoreFlags::Nothing");
    check(c.lineOfSight(0, 95.f, 120.f, 15.f, 105.f, 120.f, 15.f, true) == std::optional<bool>(true),
          "the M2 bounding mesh is skipped under ModelIgnoreFlags::M2 (WorldModel.cpp:545-552)");
    // The WMO's doodad of set 1 (the placement's set): the same box at server y 135..145.
    check(c.lineOfSight(0, 95.f, 140.f, 15.f, 105.f, 140.f, 15.f, false) == std::optional<bool>(false),
          "the placement's doodad set brings the WMO's own doodad (Doodad::ExtractSet)");
    check(c.lineOfSight(0, 95.f, 140.f, 15.f, 105.f, 140.f, 15.f, true) == std::optional<bool>(true),
          "a WMO doodad is an M2 instance for ModelIgnoreFlags::M2");
    const auto floor = c.staticFloor(0, 85.f, 100.f, 20.f, 50.f);
    check(floor && std::fabs(*floor - 5.f) < 1e-3f, "StaticMapTree::getHeight finds the collision-only floor at z 5");
    check(!c.staticFloor(0, 85.f, 100.f, 4.f, 50.f), "no static floor below the slab");
    check(!c.firstHit(0, 3000.f, 3000.f, 0.f, 3010.f, 3000.f, 0.f, false), "unknown where the ADT is not in the data");
    check(!c.firstHit(7, 95.f, 100.f, 15.f, 105.f, 100.f, 15.f, false), "unknown on a map without a Map.dbc directory");
    check(c.residentTiles() == 1 && c.residentModels() == 2, "one baked tile, the WMO and the M2 mesh cached");
    const size_t before = reads;
    c.lineOfSight(0, 95.f, 100.f, 15.f, 105.f, 100.f, 15.f, false);
    check(reads == before, "a second query reads no file again");
    const auto t = c.tile(0, 31, 31);
    check(t && t->triangles.size() == 8, "the tile holds the wall and floor (4), the M2 (2) and the doodad (2), nothing skipped");
    LocalMapCollision none({{0u, std::string("Test")}}, {}, 4, 16);
    check(!none.lineOfSight(0, 95.f, 100.f, 15.f, 105.f, 100.f, 15.f, false), "unknown without a reader");
    check(c.lineOfSight(0, 95.f, 100.f, 15.f, 95.f, 100.f, 15.f, false) == std::optional<bool>(true), "a zero-length segment is in sight");

    // LocalMapArea delegates to the same service.
    LocalMapAreaTables tables;
    tables.mapDirectory[0] = "Test";
    // 4.1896 the dynamic tree's models: display 7 is the wall WMO (a door), display 8 the box M2.
    c.setObjectModels({{7u, std::string("W\\WALL.WMO")}, {8u, std::string("M\\BOX.MDX")}, {9u, std::string("X\\OLD.MDL")}});
    const auto door = c.objectHit(7, 200.f, 200.f, 0.f, 0.f, 1.f, 195.f, 200.f, 15.f, 205.f, 200.f, 15.f, false);
    check(door && std::fabs(*door - 5.f) < 1e-3f, "a WMO game object at its position blocks after 5 yd (GameObjectModel::intersectRay)");
    const auto turned = c.objectHit(7, 200.f, 200.f, 0.f, 1.5707963f, 1.f, 200.f, 195.f, 15.f, 200.f, 205.f, 15.f, false);
    check(turned && std::fabs(*turned - 5.f) < 1e-2f, "its orientation turns the model (fromEulerAnglesZYX(o, 0, 0))");
    const auto scaled = c.objectHit(7, 200.f, 200.f, 0.f, 0.f, 2.f, 195.f, 200.f, 45.f, 205.f, 200.f, 45.f, false);
    check(scaled && std::fabs(*scaled - 5.f) < 1e-3f, "its scale grows the model (30 yd high wall at scale 2 reaches z 45)");
    const auto over = c.objectHit(7, 200.f, 200.f, 0.f, 0.f, 1.f, 195.f, 200.f, 45.f, 205.f, 200.f, 45.f, false);
    check(over && std::fabs(*over - 10.f) < 1e-3f, "a segment over the unscaled model is clear (its whole length)");
    const auto box = c.objectHit(8, 200.f, 300.f, 0.f, 0.f, 1.f, 195.f, 300.f, 15.f, 205.f, 300.f, 15.f, false);
    check(box && *box < 10.f, "an M2 game object blocks under ModelIgnoreFlags::Nothing");
    const auto boxM2 = c.objectHit(8, 200.f, 300.f, 0.f, 0.f, 1.f, 195.f, 300.f, 15.f, 205.f, 300.f, 15.f, true);
    check(boxM2 && std::fabs(*boxM2 - 10.f) < 1e-3f, "and is skipped under ModelIgnoreFlags::M2 (MOD_M2)");
    check(!c.objectHit(9, 200.f, 200.f, 0.f, 0.f, 1.f, 195.f, 200.f, 15.f, 205.f, 200.f, 15.f, false), "a .mdl display has no model");
    check(!c.objectHit(77, 200.f, 200.f, 0.f, 0.f, 1.f, 195.f, 200.f, 15.f, 205.f, 200.f, 15.f, false), "an unknown display has no model");
    // LocalCollisionData: the dynamic tree after the static one (Map::isInLineOfSight).
    LocalCollisionData data;
    check(data.inert() && data.isInLineOfSight(0, 0, 0, 0, 10, 0, 0, false), "no pack, sampler or dynamic tree: visible");
    data.setDynamicTree([](uint32_t, float, float, float, float x2, float, float) -> std::optional<float> {
        if (x2 > 5.f) return 4.f; return std::nullopt; });
    check(!data.inert() && !data.isInLineOfSight(0, 0, 0, 0, 10, 0, 0, true), "a game object in the segment blocks it, also under M2-ignore");
    check(data.isInLineOfSight(0, 0, 0, 0, 3, 0, 0, false), "a segment the object does not stand in stays visible");
    check(std::fabs(data.firstHitDistance(0, 0, 0, 0, 10, 0, 0, false) - 4.f) < 1e-3f, "getObjectHitPos takes the dynamic hit");

    LocalMapArea area(tables, reader, 4);
    check(area.lineOfSight(0, 95.f, 100.f, 15.f, 105.f, 100.f, 15.f, false) == std::optional<bool>(false),
          "LocalMapArea::lineOfSight answers from the client data");
    // The ADT carries no MCNK: the grid height is 0 everywhere. A straight path towards the wall stops in front of it.
    const auto blockedPath = area.straightPath(0, 90.5f, 100.f, 0.f, 110.5f, 100.f, 0.f);
    check(blockedPath.type == LocalPathType::Incomplete && !blockedPath.points.empty() && blockedPath.points.back().x < 100.f,
          "the straight-path fallback stops in front of the WMO wall (PATHFIND_INCOMPLETE)");
    const auto clearPath = area.straightPath(0, 60.f, 100.f, 0.f, 75.f, 100.f, 0.f);
    check(clearPath.type == LocalPathType::Normal && std::fabs(clearPath.points.back().x - 75.f) < 1e-3f,
          "an open straight path is PATHFIND_NORMAL and ends at the destination");

    // localStraightPath on synthetic ground.
    const auto ramp = [](float x, float, float) -> std::optional<float> { return x * 0.5f; };                     // ~27 deg
    const auto cliff = [](float x, float, float) -> std::optional<float> { return x < 10.f ? 0.f : 5.f; };         // a 5 yd step
    const auto hole = [](float x, float, float) -> std::optional<float> { if (x > 4.f && x < 6.f) return std::nullopt; return 0.f; };
    const auto stairs = [](float x, float, float) -> std::optional<float> { return std::floor(x) * 1.2f; };        // 1.2 yd steps
    check(localStraightPath(0, 0, 0, 20, 0, 0, ramp, {}).type == LocalPathType::Normal, "a slope under 60 degrees is walkable");
    const auto c1 = localStraightPath(0, 0, 0, 20, 0, 0, cliff, {});
    check(c1.type == LocalPathType::Incomplete && c1.points.back().x < 10.f, "a 5 yd rise is above walkableClimb and 60 degrees");
    check(localStraightPath(0, 0, 0, 20, 0, 0, hole, {}).type == LocalPathType::Incomplete, "no ground stops the path");
    check(localStraightPath(0, 0, 0, 20, 0, 0, stairs, {}).type == LocalPathType::Normal, "1.2 yd steps are within walkableClimb (1.6 yd)");
    const auto wall = [](float, float, float, float bx, float, float) -> std::optional<bool> { return bx > 3.f; };
    check(localStraightPath(0, 0, 0, 20, 0, 0, ramp, wall).type == LocalPathType::Incomplete, "static geometry between samples stops it");
    const auto immediate = [](float, float, float, float, float, float) -> std::optional<bool> { return true; };
    check(localStraightPath(0, 0, 0, 20, 0, 0, ramp, immediate).type == LocalPathType::NoPath, "blocked at the first step: PATHFIND_NOPATH");
    const auto unknown = localStraightPath(0, 0, 0, 20, 0, 0, [](float, float, float) { return std::optional<float>{}; }, {});
    check(unknown.type == LocalPathType::NotUsingPath && unknown.points.size() == 2, "no ground known: the shortcut, as without mmaps");

    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
