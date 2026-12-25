// WMO group liquids (MLIQ inside MOGP) through the real WMOLoader::loadGroup:
// vertex grid, 8-byte vertices (4 flow bytes + float height), per-tile flags,
// and the group's liquid type standing in for a zero material.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "pipeline/wmo_loader.hpp"
using namespace wowee::pipeline;

static void put32(std::vector<uint8_t>& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
static void putF(std::vector<uint8_t>& b, float f) { uint32_t v; std::memcpy(&v, &f, 4); put32(b, v); }
static void put16(std::vector<uint8_t>& b, uint16_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); }

static std::vector<uint8_t> groupFile(uint16_t material, uint32_t groupLiquidType, bool withHeights) {
    std::vector<uint8_t> mliq;
    put32(mliq, 3); put32(mliq, 2); put32(mliq, 2); put32(mliq, 1);   // 3x2 vertices, 2x1 tiles
    putF(mliq, 10.0f); putF(mliq, 20.0f); putF(mliq, 5.0f); put16(mliq, material);
    if (withHeights) for (int i = 0; i < 6; ++i) { put32(mliq, 0x01020304); putF(mliq, 5.0f + 0.25f * i); }
    mliq.push_back(0x00); mliq.push_back(0x0F);                       // tile 1: do not render
    std::vector<uint8_t> mogp(68, 0);
    std::memcpy(&mogp[8], "\x00\x00\x00\x00", 4);                      // flags
    // liquid type sits in the header at offset 0x34 in WotLK groups
    for (int i = 0; i < 4; ++i) mogp[0x34 + i] = uint8_t(groupLiquidType >> (8 * i));
    put32(mogp, 0x4D4C4951); put32(mogp, uint32_t(mliq.size()));
    mogp.insert(mogp.end(), mliq.begin(), mliq.end());
    std::vector<uint8_t> file;
    put32(file, 0x4D564552); put32(file, 4); put32(file, 17);           // MVER 17
    put32(file, 0x4D4F4750); put32(file, uint32_t(mogp.size()));
    file.insert(file.end(), mogp.begin(), mogp.end());
    return file;
}

int main() {
    WMOModel model;
    model.groups.resize(1);
    // A group with no vertices reports false (nothing to draw), but its liquid is read all the same.
    (void)WMOLoader::loadGroup(groupFile(3, 0, true), model, 0);
    const WMOLiquid& l = model.groups[0].liquid;
    assert(l.hasLiquid() && l.xVerts == 3 && l.yVerts == 2 && l.xTiles == 2 && l.yTiles == 1);
    assert(l.basePosition.x == 10.0f && l.basePosition.y == 20.0f && l.basePosition.z == 5.0f && l.materialId == 3);
    assert(l.heights.size() == 6);
    for (int i = 0; i < 6; ++i) assert(std::fabs(l.heights[i] - (5.0f + 0.25f * i)) < 1e-6f);
    assert(l.flags.size() == 2 && l.flags[0] == 0x00 && (l.flags[1] & 0x0F) == 0x0F);
    // A zero material takes the group header's liquid type; too short a payload falls back to the base height.
    WMOModel second; second.groups.resize(1);
    (void)WMOLoader::loadGroup(groupFile(0, 13, false), second, 0);
    const WMOLiquid& f = second.groups[0].liquid;
    assert(f.materialId == 13 && f.heights.size() == 6);
    for (float h : f.heights) assert(h == 5.0f);
    std::printf("PASS WMO liquid: MLIQ 3x2 vertices / 2x1 tiles, base and material, 8-byte vertex heights, per-tile no-render flag, liquid-type fallback and flat fallback read through WMOLoader::loadGroup\n");
    return 0;
}
