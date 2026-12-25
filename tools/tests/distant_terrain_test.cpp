// WDL far terrain: a synthetic WDL through WDLLoader (src/pipeline/wdl_loader.cpp)
// and buildDistantTerrainMesh / distantTileVisible
// (include/rendering/distant_terrain_mesh.hpp), checked against the ADT
// placement TerrainMeshGenerator uses so a far tile covers its ADT's ground.
#include "pipeline/wdl_loader.hpp"
#include "pipeline/terrain_mesh.hpp"
#include "rendering/distant_terrain_mesh.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
using namespace wowee;
static void u32(std::vector<uint8_t>& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
static void tag(std::vector<uint8_t>& b, const char* cc, uint32_t size) { for (int i = 3; i >= 0; --i) b.push_back(uint8_t(cc[i])); u32(b, size); }
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }
int main() {
    std::vector<uint8_t> f;
    tag(f, "MVER", 4); u32(f, 18);
    const size_t maof = f.size() + 8;
    tag(f, "MAOF", 64 * 64 * 4); f.resize(f.size() + 64 * 64 * 4, 0);
    auto addTile = [&](int x, int y, int16_t base, bool slope) {
        const uint32_t at = uint32_t(f.size());
        std::memcpy(&f[maof + size_t(y * 64 + x) * 4], &at, 4);
        tag(f, "MARE", (17 * 17 + 16 * 16) * 2);
        for (int r = 0; r < 17; ++r) for (int c = 0; c < 17; ++c) {
            int16_t h = int16_t(base + (slope ? c * 10 : 0));
            f.push_back(uint8_t(h)); f.push_back(uint8_t(uint16_t(h) >> 8));
        }
        f.resize(f.size() + 16 * 16 * 2, 0);
    };
    addTile(32, 48, 100, false);
    addTile(33, 48, 50, true);
    // A bad offset (no MARE there) is skipped, not trusted.
    const uint32_t bogus = 12; std::memcpy(&f[maof + size_t(10 * 64 + 10) * 4], &bogus, 4);
    const auto wdl = pipeline::WDLLoader::load(f);
    assert(wdl.loaded && wdl.tileCount() == 2 && wdl.hasTile(32, 48) && wdl.hasTile(33, 48) && !wdl.hasTile(10, 10));
    assert((*wdl.tile(33, 48))[5] == 100);   // row 0, col 5: 50 + 5 * 10

    const auto mesh = rendering::buildDistantTerrainMesh(wdl);
    assert(mesh.tiles.size() == 2 && mesh.vertices.size() == 2 * 81 && mesh.indices.size() == 2 * 8 * 8 * 6);
    const auto& t0 = mesh.tiles[0];
    assert(t0.x == 32 && t0.y == 48 && t0.indexCount == 384 && t0.firstIndex == 0);
    // Corners land where TerrainMeshGenerator puts the ADT's corners: render X from the tile's y
    // and the row, render Y from its x and the column; lowered 2 yd.
    const float TS = 1600.0f / 3.0f;
    const auto& v0 = mesh.vertices[0];
    assert(near(v0.position[0], (32.0f - 48) * TS) && near(v0.position[1], (32.0f - 32) * TS) && near(v0.position[2], 98.0f));
    const auto& vEnd = mesh.vertices[80];
    assert(near(vEnd.position[0], (32.0f - 49) * TS) && near(vEnd.position[1], (32.0f - 33) * TS));
    // The same corner from the ADT side: chunk (0,0) vertex 0 of tile (32,48).
    pipeline::ADTTerrain adt; adt.loaded = true; adt.coord = {32, 48};
    for (auto& c : adt.chunks) { c.heightMap.loaded = true; c.heightMap.heights.fill(0.0f); c.normals.fill(0); }
    const auto adtMesh = pipeline::TerrainMeshGenerator::generate(adt);
    const auto& a0 = adtMesh.getChunk(0, 0).vertices.at(0);
    const auto& a1 = adtMesh.getChunk(15, 15).vertices.at(144);
    assert(near(a0.position[0], v0.position[0]) && near(a0.position[1], v0.position[1]));
    assert(near(a1.position[0], vEnd.position[0]) && near(a1.position[1], vEnd.position[1]));
    // Flat tile: straight-up normals; sloped tile (height rises with the column, i.e. as render Y falls):
    // the normal leans towards +Y.
    for (int i = 0; i < 81; ++i) assert(near(mesh.vertices[i].normal[2], 1.0f));
    const auto& s = mesh.vertices[81 + 40];
    assert(s.normal[1] > 0.0f && near(s.normal[0], 0.0f));
    // Neighbouring tiles share their edge exactly: tile 32's last column = tile 33's first.
    assert(near(mesh.vertices[8].position[1], mesh.vertices[81].position[1]));
    // Visibility: within the view distance of the camera (2D distance to the tile rectangle).
    const glm::vec3 inside((32.0f - 48.5f) * TS, (32.0f - 32.5f) * TS, 0);
    assert(rendering::distantTileVisible(t0, inside, 10.0f));
    const glm::vec3 away = inside + glm::vec3(2000.0f, 0, 0);
    assert(!rendering::distantTileVisible(t0, away, 1500.0f) && rendering::distantTileVisible(t0, away, 1800.0f));
    // The renderer skips resident tiles and draws after the chunks; the map change loads the WDL.
    auto read = [](const char* p) { std::ifstream f(p); std::stringstream ss; ss << f.rdbuf(); return ss.str(); };
    const std::string tr = read("src/rendering/terrain_renderer.cpp"), r = read("src/rendering/renderer.cpp");
    assert(tr.find("if (residentTileScratch_.count(tile.y * 64 + tile.x)) continue;") != std::string::npos);
    assert(tr.find("if (!distantTileVisible(tile, camPos, maxViewDistance_)) continue;") != std::string::npos);
    assert(r.find("terrainRenderer->setDistantTerrain(wdl);") != std::string::npos);
    std::puts("PASS WDL far terrain: MAOF/MARE read (bad offsets skipped), 9x9 grid per tile at the ADT's own placement, lowered 2 yd, shared edges, slope normals, view-distance test, resident tiles skipped");
    return 0;
}
