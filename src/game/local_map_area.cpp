// the realm's runtime map data (include/game/local_map_area.hpp).
#include "game/local_map_area.hpp"
#include "game/local_ground_height.hpp"

#include "pipeline/adt_loader.hpp"
#include "pipeline/wdt_loader.hpp"
#include "pipeline/wmo_group_path.hpp"
#include "pipeline/wmo_loader.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <list>
#include <map>
#include <mutex>
#include <set>
#include <tuple>
#include <unordered_map>

namespace wowee::game {
namespace {

constexpr float kGridSize = 533.33333f;          // SIZE_OF_GRIDS
constexpr float kMapHalf = 32.f * kGridSize;     // the vmap internal origin offset (32 * 533.33333)
constexpr int kMapResolution = 128;              // MAP_RESOLUTION
constexpr float kGroundTolerance = 0.05f;        // GROUND_HEIGHT_TOLERANCE
constexpr float kPi = 3.14159265358979323846f;
constexpr uint16_t kHoleH[4] = {0x1111, 0x2222, 0x4444, 0x8888};  // holetab_h
constexpr uint16_t kHoleV[4] = {0x000F, 0x00F0, 0x0F00, 0xF000};  // holetab_v

struct Vec3 { float x = 0, y = 0, z = 0; };
struct Mat3 {
    float m[3][3]{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Vec3 mul(const Vec3& v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    Vec3 mulTransposed(const Vec3& v) const {
        return {m[0][0] * v.x + m[1][0] * v.y + m[2][0] * v.z, m[0][1] * v.x + m[1][1] * v.y + m[2][1] * v.z,
                m[0][2] * v.x + m[1][2] * v.y + m[2][2] * v.z};
    }
};
Mat3 multiply(const Mat3& a, const Mat3& b) {
    Mat3 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
    return r;
}
/// G3D::Matrix3::fromEulerAnglesZYX(yaw, pitch, roll) from the MODF rotation (y, x, z) in degrees, as
/// ModelPosition::init builds it (the same composition tools/local_realm/extract_collision.cpp uses).
Mat3 placementRotation(const float rotation[3]) {
    const float yaw = kPi * rotation[1] / 180.f, pitch = kPi * rotation[0] / 180.f, roll = kPi * rotation[2] / 180.f;
    Mat3 z, y, x;
    float c = std::cos(yaw), s = std::sin(yaw);
    z.m[0][0] = c; z.m[0][1] = -s; z.m[1][0] = s; z.m[1][1] = c;
    c = std::cos(pitch); s = std::sin(pitch);
    y.m[0][0] = c; y.m[0][2] = s; y.m[2][0] = -s; y.m[2][2] = c;
    c = std::cos(roll); s = std::sin(roll);
    x.m[1][1] = c; x.m[1][2] = -s; x.m[2][1] = s; x.m[2][2] = c;
    return multiply(z, multiply(y, x));
}
/// wmo.h fixCoords(v) = (v.z, v.x, v.y): ADT placement space -> the vmap internal space.
Vec3 fixCoords(const float v[3]) { return {v[2], v[0], v[1]}; }
/// VMapManager2::convertPositionToInternalRep: (mid - x, mid - y, z).
Vec3 toInternal(float x, float y, float z) { return {kMapHalf - x, kMapHalf - y, z}; }

uint32_t readU32(const std::vector<uint8_t>& d, size_t o) {
    uint32_t v = 0;
    if (o + 4 <= d.size()) std::memcpy(&v, d.data() + o, 4);
    return v;
}

struct Placement {
    std::string path;
    Vec3 origin;          // vmap internal space
    Mat3 rotation;
    Vec3 lo, hi;          // internal-space bounds of the placement (MODF extents through fixCoords)
    int32_t nameSet = 0;
};

struct Tile {
    bool terrain = false;                    // an ADT was read for this tile
    std::array<uint16_t, 256> area{};        // area cells in AzerothCore's order: [lx * 16 + ly]
    std::array<uint16_t, 256> holes{};       // the 4x4 hole mask per cell, same order
    std::vector<float> v9, v8;               // 129 x 129 and 128 x 128, [x * 129 + y] / [x * 128 + y]
    std::vector<Placement> placements;
    // the liquid map_extractor writes: heights per V9 vertex (NaN where none) and a kind per square
    // (0 none, 1 water, 2 ocean, 3 magma, 4 slime, 5 dark water); empty when the ADT has no liquid.
    std::vector<float> liquidV9;
    std::vector<uint8_t> liquidKind;
    // P20 map_extractor's per-cell liquid_entry (the LiquidType id) and liquid_flags (MAP_LIQUID_TYPE_*), and the rows /
    // columns of the squares shown (the liquid header's offset, width and height: liquid_height outside the shown squares
    // is CONF_use_minHeight -500 inside that rectangle, nothing outside it).
    std::array<uint16_t, 256> liquidEntry{};
    std::array<uint8_t, 256> liquidFlags{};
    int liquidMinRow = 255, liquidMinCol = 255, liquidMaxRow = -1, liquidMaxCol = -1;
    size_t bytes() const { return sizeof(Tile) + (v9.size() + v8.size() + liquidV9.size()) * sizeof(float) + liquidKind.size() +
                                  placements.size() * sizeof(Placement); }
};

struct WmoGroupBox { Vec3 lo, hi; int32_t groupId = -1; bool groupIdRead = false; };
/// P20 one group of the vmap's WorldModel (vmap4_extractor WMOGroup::ConvertToVMAPGroupWmo, TileAssembler's
/// GroupModel_Raw): the MOGP flags and box (GroupModel::iBound), the collision triangles with their tree (meshTree), and
/// the WmoLiquid - its type and, from MLIQ, the tile corner, the vertex heights and the tile flags; without MLIQ a flat
/// level at the box's top.
struct WmoGroupModel {
    uint32_t mogpFlags = 0;
    int32_t groupId = -1;
    Vec3 lo, hi;
    std::vector<LocalCollisionVec3> vertices;
    std::vector<LocalCollisionTriangle> triangles;
    LocalCollisionBih mesh;
    bool liquid = false;
    uint32_t liquidType = 0, tilesX = 0, tilesY = 0;
    Vec3 corner;
    std::vector<float> heights;
    std::vector<uint8_t> tileFlags;
    size_t bytes() const {
        return sizeof(WmoGroupModel) + vertices.size() * sizeof(LocalCollisionVec3) + triangles.size() * sizeof(LocalCollisionTriangle) +
               (mesh.tree().size() + mesh.objects().size()) * 4 + heights.size() * 4 + tileFlags.size();
    }
};
struct WmoRoot {
    bool loaded = false;
    int32_t rootId = 0;
    std::vector<WmoGroupBox> groups;
    uint32_t flags = 0;                       // P20 MOHD flags (4: the groups name LiquidType.dbc ids)
    std::vector<uint8_t> groupNames;          // P20 MOGN (WMOGroup::ShouldSkip's "antiportal")
    bool modelLoaded = false;                 // P20 the WorldModel's groups (models), read on the first liquid query
    std::vector<WmoGroupModel> models;
    float extent = 0;                         // groupTree.bound().extent().length()
};

constexpr float kLiquidTileSize = 533.333f / 128.f;  // LIQUID_TILE_SIZE
constexpr float kInvalidHeight = -100000.f;          // INVALID_HEIGHT / VMAP_INVALID_HEIGHT
constexpr size_t kMaxWmoModelBytes = size_t(64) << 20;

/// WMOGroup::GetLiquidTypeId.
uint32_t wmoLiquidTypeId(uint32_t id, uint32_t mogpFlags) {
    if (id < 21 && id) {
        switch ((uint8_t(id) - 1) & 3) {
            case 0: return ((mogpFlags & 0x80000u) != 0) + 13;
            case 1: return 14;
            case 2: return 19;
            case 3: return 20;
            default: break;
        }
    }
    return id;
}

/// P20 one group file as the vmap keeps it; false where WMOGroup::ShouldSkip leaves it out of the WorldModel.
bool readWmoGroupModel(const std::vector<uint8_t>& data, uint32_t rootFlags, const std::vector<uint8_t>& groupNames,
                       WmoGroupModel& out) {
    const uint8_t* mopy = nullptr; size_t mopySize = 0;
    const uint8_t* movi = nullptr; size_t moviSize = 0;
    const uint8_t* movt = nullptr; size_t movtSize = 0;
    const uint8_t* mliq = nullptr; size_t mliqSize = 0;
    bool header = false;
    uint32_t groupLiquid = 0;
    for (size_t at = 0; at + 8 <= data.size();) {
        const uint32_t magic = readU32(data, at), size = readU32(data, at + 4);
        at += 8;
        if (size > data.size() - at) break;
        if (magic == 0x4D4F4750u) {  // MOGP: a 0x44-byte header, then its own chunk stream
            if (at + 0x44 > data.size()) return false;
            const uint32_t nameOffset = readU32(data, at);
            out.mogpFlags = readU32(data, at + 8);
            if (out.mogpFlags & 0x80u) return false;        // unreachable
            if (out.mogpFlags & 0x4000000u) return false;   // antiportal
            if (nameOffset < groupNames.size()) {
                const char* name = reinterpret_cast<const char*>(groupNames.data() + nameOffset);
                if (std::string(name, strnlen(name, groupNames.size() - nameOffset)) == "antiportal") return false;
            }
            float box[6];
            std::memcpy(box, data.data() + at + 12, 24);
            out.lo = {box[0], box[1], box[2]};
            out.hi = {box[3], box[4], box[5]};
            groupLiquid = readU32(data, at + 52);
            out.groupId = int32_t(readU32(data, at + 56));
            // wmo.cpp:212-221 "according to WoW.Dev Wiki"
            if (rootFlags & 4) groupLiquid = wmoLiquidTypeId(groupLiquid, out.mogpFlags);
            else if (groupLiquid == 15) groupLiquid = 0;
            else groupLiquid = wmoLiquidTypeId(groupLiquid + 1, out.mogpFlags);
            header = true;
            at += 0x44;
            continue;
        }
        if (magic == 0x4D4F5059u) { mopy = data.data() + at; mopySize = size; }        // MOPY
        else if (magic == 0x4D4F5649u) { movi = data.data() + at; moviSize = size; }   // MOVI
        else if (magic == 0x4D4F5654u) { movt = data.data() + at; movtSize = size; }   // MOVT
        else if (magic == 0x4D4C4951u) { mliq = data.data() + at; mliqSize = size; }   // MLIQ
        at += size;
    }
    if (!header) return false;
    // The collision triangles (wmo.cpp:396-416), MOVT unchanged (wmo.cpp:368).
    if (mopy && movi && movt && movtSize % 12 == 0) {
        const size_t triangles = std::min(mopySize / 2, moviSize / 6), count = movtSize / 12;
        std::vector<uint32_t> used(count, UINT32_MAX);
        for (size_t i = 0; i < triangles; ++i) {
            const uint8_t flags = mopy[2 * i], material = mopy[2 * i + 1];
            const bool render = (flags & 0x20) && !(flags & 0x04);
            if (!((flags & 0x08) || render || material == 0xFF)) continue;
            uint16_t idx[3];
            std::memcpy(idx, movi + i * 6, 6);
            if (idx[0] >= count || idx[1] >= count || idx[2] >= count) continue;
            uint32_t tri[3];
            for (int k = 0; k < 3; ++k) {
                if (used[idx[k]] == UINT32_MAX) {
                    float v[3];
                    std::memcpy(v, movt + size_t(idx[k]) * 12, 12);
                    used[idx[k]] = uint32_t(out.vertices.size());
                    out.vertices.push_back({v[0], v[1], v[2]});
                }
                tri[k] = used[idx[k]];
            }
            out.triangles.push_back({tri[0], tri[1], tri[2], 0u});
        }
        out.mesh.build(uint32_t(out.triangles.size()), [&](uint32_t i) {
            LocalCollisionBox box;
            for (const auto index : {out.triangles[i].a, out.triangles[i].b, out.triangles[i].c}) {
                LocalCollisionBox one; one.lo = one.hi = out.vertices[index];
                box.merge(one);
            }
            return box;
        });
    }
    // MLIQ (wmo.cpp:258-282): WMOLiquidHeader {int xverts, yverts, xtiles, ytiles; float pos[3]; short material}, the
    // vertices (two uint16, a float height each), one flag byte per tile; the legacy type from the first used tile.
    if (mliq && mliqSize >= 30) {
        int32_t hdr[4];
        std::memcpy(hdr, mliq, 16);
        float pos[3];
        std::memcpy(pos, mliq + 16, 12);
        const int64_t verts = int64_t(hdr[0]) * hdr[1], tiles = int64_t(hdr[2]) * hdr[3];
        if (hdr[0] >= 0 && hdr[1] >= 0 && hdr[2] >= 0 && hdr[3] >= 0 && verts <= 1 << 20 && tiles <= 1 << 20 &&
            30 + size_t(verts) * 8 + size_t(tiles) <= mliqSize) {
            out.liquid = true;
            out.tilesX = uint32_t(hdr[2]); out.tilesY = uint32_t(hdr[3]);
            out.corner = {pos[0], pos[1], pos[2]};
            out.heights.resize(size_t(verts));
            for (int64_t i = 0; i < verts; ++i) std::memcpy(&out.heights[size_t(i)], mliq + 30 + size_t(i) * 8 + 4, 4);
            out.tileFlags.assign(mliq + 30 + size_t(verts) * 8, mliq + 30 + size_t(verts) * 8 + size_t(tiles));
            if (!groupLiquid)
                for (const uint8_t b : out.tileFlags)
                    if ((b & 0xF) != 15) { groupLiquid = wmoLiquidTypeId((b & 0xF) + 1u, out.mogpFlags); break; }
            // WmoLiquid(width, height, ...) keeps the tiles only when both are non-zero (WorldModel.cpp:107-120).
            if (!out.tilesX || !out.tilesY) { out.tilesX = out.tilesY = 0; out.heights.assign(1, out.heights.empty() ? 0.f : out.heights[0]); out.tileFlags.clear(); }
        }
    }
    out.liquidType = groupLiquid;
    if (!out.liquid && groupLiquid) {  // TileAssembler.cpp:553-557: no MLIQ, the group box's top
        out.liquid = true;
        out.heights.assign(1, out.hi.z);
    }
    return true;
}

/// P20 WmoLiquid::GetLiquidHeight (WorldModel.cpp:166-230) in the model's own space.
bool wmoLiquidHeight(const WmoGroupModel& g, const Vec3& pos, float& height) {
    if (!g.liquid || g.heights.empty()) return false;
    if (g.tileFlags.empty()) { height = g.heights[0]; return true; }
    const float txf = (pos.x - g.corner.x) / kLiquidTileSize, tyf = (pos.y - g.corner.y) / kLiquidTileSize;
    if (txf < 0.f || tyf < 0.f) return false;
    const uint32_t tx = uint32_t(txf), ty = uint32_t(tyf);
    if (tx >= g.tilesX || ty >= g.tilesY) return false;
    if ((g.tileFlags[tx + ty * g.tilesX] & 0x0F) == 0x0F) return false;
    const float dx = txf - float(tx), dy = tyf - float(ty);
    const uint32_t row = g.tilesX + 1;
    const auto h = [&](uint32_t i) { return i < g.heights.size() ? g.heights[i] : 0.f; };
    if (dx > dy) {
        const float sx = h(tx + 1 + ty * row) - h(tx + ty * row), sy = h(tx + 1 + (ty + 1) * row) - h(tx + 1 + ty * row);
        height = h(tx + ty * row) + dx * sx + dy * sy;
    } else {
        const float sx = h(tx + 1 + (ty + 1) * row) - h(tx + (ty + 1) * row), sy = h(tx + (ty + 1) * row) - h(tx + ty * row);
        height = h(tx + ty * row) + dx * sx + dy * sy;
    }
    return true;
}

/// P20 GroupModel::IntersectRay over the group's collision triangles (the nearest hit within `distance`).
bool wmoGroupRay(const WmoGroupModel& g, const LocalCollisionVec3& origin, const LocalCollisionVec3& dir, float& distance) {
    if (g.triangles.empty()) return false;
    bool hit = false;
    g.mesh.intersectRay(origin, dir, [&](uint32_t i, float& maxDist) {
        if (localCollisionIntersectTriangle(g.triangles[i], g.vertices, origin, dir, maxDist)) { hit = true; return true; }
        return false;
    }, distance, false);
    return hit;
}

enum WmoInside { kInside = 0, kMaybeInside = 1, kAbove = 2, kOutOfBounds = -1 };
/// P20 GroupModel::IsInsideObject (WorldModel.cpp:463-494).
WmoInside wmoInsideObject(const WmoGroupModel& g, const LocalCollisionVec3& origin, const LocalCollisionVec3& dir, float& zDist) {
    if (g.triangles.empty() || origin.x < g.lo.x || origin.y < g.lo.y || origin.z < g.lo.z || origin.x > g.hi.x || origin.y > g.hi.y)
        return kOutOfBounds;  // IsInsideOrAboveBound
    const auto& b = g.mesh.bounds();
    if (b.hi.z >= origin.z) {
        float dist = std::numeric_limits<float>::infinity();
        if (wmoGroupRay(g, origin, dir, dist)) { zDist = dist - 0.1f; return kInside; }
        if (origin.x >= b.lo.x && origin.y >= b.lo.y && origin.z >= b.lo.z && origin.x <= b.hi.x && origin.y <= b.hi.y && origin.z <= b.hi.z)
            return kMaybeInside;
    } else {
        float dist = std::numeric_limits<float>::infinity();
        const float delta = origin.z - b.hi.z;
        if (wmoGroupRay(g, origin + dir * delta, dir, dist)) { zDist = dist - 0.1f + delta; return kAbove; }
    }
    return kOutOfBounds;
}

} // namespace

struct LocalMapArea::Impl {
    LocalMapAreaTables tables;
    std::unique_ptr<LocalMapCollision> collision; // 4.1894 its own lock and caches
    std::unique_ptr<LocalNavMesh> nav;            // 4.1899 the navigation tiles (single-threaded: the realm's tick)
    Reader reader;
    size_t maxTiles = 24;
    std::mutex mutex;
    using Key = uint64_t;
    std::list<Key> lru;
    std::unordered_map<Key, std::pair<std::shared_ptr<Tile>, std::list<Key>::iterator>> tiles;
    std::set<Key> missing;                                     // tiles whose ADT is not there (bounded below)
    std::unordered_map<uint32_t, std::optional<pipeline::WDTInfo>> wdts;
    std::unordered_map<std::string, WmoRoot> roots;
    std::map<std::tuple<int32_t, int32_t, int32_t>, uint32_t> wmoAreaIndex;
    std::set<int32_t> wmoAreaRoots;

    static Key key(uint32_t map, int gx, int gy) { return (uint64_t(map) << 16) | (uint64_t(gx) << 8) | uint64_t(gy); }

    const std::string* directory(uint32_t map) const {
        const auto it = tables.mapDirectory.find(map);
        return it == tables.mapDirectory.end() || it->second.empty() ? nullptr : &it->second;
    }

    const pipeline::WDTInfo* wdt(uint32_t map) {
        auto it = wdts.find(map);
        if (it == wdts.end()) {
            std::optional<pipeline::WDTInfo> info;
            if (const auto* dir = directory(map)) {
                const auto bytes = reader("World\\Maps\\" + *dir + "\\" + *dir + ".wdt");
                if (!bytes.empty()) info = pipeline::parseWDT(bytes);
            }
            it = wdts.emplace(map, std::move(info)).first;
        }
        return it->second ? &*it->second : nullptr;
    }

    /// map_extractor: the grid (gx, gy) file is built from <map>_<gy>_<gx>.adt.
    std::shared_ptr<Tile> tile(uint32_t map, int gx, int gy) {
        if (gx < 0 || gy < 0 || gx > 63 || gy > 63) return nullptr;
        const Key k = key(map, gx, gy);
        if (const auto it = tiles.find(k); it != tiles.end()) {
            lru.splice(lru.begin(), lru, it->second.second);
            return it->second.first;
        }
        if (missing.count(k)) return nullptr;
        const auto* dir = directory(map);
        if (!dir) return nullptr;
        const auto bytes = reader("World\\Maps\\" + *dir + "\\" + *dir + "_" + std::to_string(gy) + "_" + std::to_string(gx) + ".adt");
        if (bytes.empty()) {
            if (missing.size() > 4096) missing.clear();
            missing.insert(k);
            return nullptr;
        }
        const auto terrain = pipeline::ADTLoader::load(bytes);
        if (!terrain.isLoaded()) { missing.insert(k); return nullptr; }
        auto t = std::make_shared<Tile>();
        t->terrain = true;
        t->v9.assign(129 * 129, 0.f);
        t->v8.assign(128 * 128, 0.f);
        // map_extractor: cells[i][j] is MCIN entry i * 16 + j, i = the cell's IndexY, j = its IndexX. Area cell i * 16 + j,
        // V9[i * 8 + y][j * 8 + x] = ypos + MCVT[y * 17 + x], V8[i * 8 + y][j * 8 + x] = ypos + MCVT[y * 17 + 9 + x].
        for (const auto& chunk : terrain.chunks) {
            if (chunk.indexX > 15 || chunk.indexY > 15) continue;
            const int i = int(chunk.indexY), j = int(chunk.indexX);
            t->area[size_t(i * 16 + j)] = uint16_t(chunk.areaId);
            t->holes[size_t(i * 16 + j)] = chunk.holes;
            const float base = chunk.position[2];
            for (int y = 0; y <= 8; ++y)
                for (int x = 0; x <= 8; ++x)
                    t->v9[size_t((i * 8 + y) * 129 + j * 8 + x)] =
                        base + (chunk.hasHeightMap() ? chunk.heightMap.heights[size_t(y * 17 + x)] : 0.f);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    t->v8[size_t((i * 8 + y) * 128 + j * 8 + x)] =
                        base + (chunk.hasHeightMap() ? chunk.heightMap.heights[size_t(y * 17 + 9 + x)] : 0.f);
        }
        // the liquid (map_extractor: MH2O layers per cell, the existence bitmap per square, the vertex heights;
        // the type through LiquidType.dbc's Type; an ocean square with the Deep flag is dark water). P20 as
        // map_extractor's System.cpp:727-790 reads it: the first MH2O instance of each cell alone (GetLiquidInstance),
        // a vertex height of 0 where the instance has none (GetLiquidHeight), and the cell's liquid_entry / liquid_flags.
        for (size_t c = 0; c < terrain.waterData.size(); ++c) {
            const int i = int(c / 16), j = int(c % 16);
            if (terrain.waterData[c].layers.empty()) continue;
            const auto& layer = terrain.waterData[c].layers.front();
            if (t->liquidV9.empty()) { t->liquidV9.assign(129 * 129, std::nanf("")); t->liquidKind.assign(128 * 128, 0); }
            uint8_t kind = 0;
            if (const auto it = tables.liquidKind.find(layer.liquidType); it != tables.liquidKind.end()) kind = it->second;
            else if (layer.liquidType >= 1 && layer.liquidType <= 12) kind = uint8_t((layer.liquidType - 1) % 4);
            uint8_t code = uint8_t(kind + 1);
            if (kind == 1 && layer.deep) code = 5;
            t->liquidEntry[c] = layer.liquidType;
            t->liquidFlags[c] |= uint8_t((1u << kind) | (kind == 1 && layer.deep ? kLocalLiquidTypeDarkWater : 0u));
            for (int row = 0; row <= layer.height; ++row)
                for (int col = 0; col <= layer.width; ++col) {
                    const size_t v = size_t(row) * size_t(layer.width + 1) + size_t(col);
                    const float h = !layer.heightData ? 0.f : v < layer.heights.size() ? layer.heights[v] : layer.minHeight;
                    t->liquidV9[size_t((i * 8 + layer.y + row) * 129 + j * 8 + layer.x + col)] = h;
                }
            for (int row = 0; row < layer.height; ++row)
                for (int col = 0; col < layer.width; ++col) {
                    const int bit = (layer.y + row) * 8 + layer.x + col;
                    if (layer.mask.size() == 8 && !(layer.mask[size_t(bit / 8)] & (1u << (bit % 8)))) continue;
                    const int R = i * 8 + layer.y + row, C = j * 8 + layer.x + col;
                    t->liquidKind[size_t(R * 128 + C)] = code;
                    t->liquidMinRow = std::min(t->liquidMinRow, R); t->liquidMaxRow = std::max(t->liquidMaxRow, R);
                    t->liquidMinCol = std::min(t->liquidMinCol, C); t->liquidMaxCol = std::max(t->liquidMaxCol, C);
                }
        }
        // P20 every WMO placement: the area lookup and the vmap's liquid (GetLocationInfo) read them.
        {
            for (const auto& p : terrain.wmoPlacements) {
                if (p.nameId >= terrain.wmoNames.size()) continue;
                Placement out;
                out.path = terrain.wmoNames[p.nameId];
                float pos[3] = {p.position[0], p.position[1], p.position[2]};
                if (pos[0] == 0.f && pos[2] == 0.f) { pos[0] = kMapHalf; pos[2] = kMapHalf; } // wmo.cpp world-spawn case
                out.origin = fixCoords(pos);
                out.rotation = placementRotation(p.rotation);
                const Vec3 a = fixCoords(p.extentLower), b = fixCoords(p.extentUpper);
                out.lo = {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
                out.hi = {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
                out.nameSet = int32_t(p.nameSet);
                t->placements.push_back(std::move(out));
            }
        }
        tiles.emplace(k, std::make_pair(t, lru.insert(lru.begin(), k)));
        while (tiles.size() > maxTiles) {
            tiles.erase(lru.back());
            lru.pop_back();
        }
        return t;
    }

    WmoRoot& root(const std::string& path) {
        auto& r = roots[path];
        if (r.loaded) return r;
        r.loaded = true;
        const auto bytes = reader(path);
        if (bytes.empty()) return r;
        const auto model = pipeline::WMOLoader::load(bytes);
        r.rootId = int32_t(model.wmoId);
        for (const auto& g : model.groupInfo)
            r.groups.push_back({{g.boundingBoxMin.x, g.boundingBoxMin.y, g.boundingBoxMin.z},
                                {g.boundingBoxMax.x, g.boundingBoxMax.y, g.boundingBoxMax.z}});
        // P20 WMORoot::open: MOHD's flags (data offset 60) and the MOGN group names.
        for (size_t o = 0; o + 8 <= bytes.size();) {
            const uint32_t magic = readU32(bytes, o), size = readU32(bytes, o + 4);
            if (size > bytes.size() - o - 8) break;
            if (magic == 0x4D4F4844u && size >= 64) r.flags = readU32(bytes, o + 8 + 60);
            else if (magic == 0x4D4F474Eu) r.groupNames.assign(bytes.begin() + long(o + 8), bytes.begin() + long(o + 8 + size));
            o += 8 + size;
        }
        return r;
    }

    size_t wmoModelBytes = 0;
    /// P20 the root's WorldModel: every group the vmap keeps (readWmoGroupModel), read once; the cache of these is
    /// dropped whole past kMaxWmoModelBytes.
    WmoRoot& rootModel(const std::string& path) {
        auto& r = root(path);
        if (r.modelLoaded) return r;
        if (wmoModelBytes > kMaxWmoModelBytes) {
            for (auto& [name, other] : roots) { other.models.clear(); other.models.shrink_to_fit(); other.modelLoaded = false; }
            wmoModelBytes = 0;
        }
        r.modelLoaded = true;
        Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
        for (uint32_t gi = 0; gi < r.groups.size(); ++gi)
            for (const auto& candidate : pipeline::wmoGroupCandidates(path, gi)) {
                const auto bytes = reader(candidate);
                if (bytes.empty()) continue;
                WmoGroupModel g;
                if (readWmoGroupModel(bytes, r.flags, r.groupNames, g)) {
                    lo = {std::min(lo.x, g.lo.x), std::min(lo.y, g.lo.y), std::min(lo.z, g.lo.z)};
                    hi = {std::max(hi.x, g.hi.x), std::max(hi.y, g.hi.y), std::max(hi.z, g.hi.z)};
                    wmoModelBytes += g.bytes();
                    r.models.push_back(std::move(g));
                }
                break;
            }
        if (!r.models.empty()) r.extent = std::sqrt((hi.x - lo.x) * (hi.x - lo.x) + (hi.y - lo.y) * (hi.y - lo.y) + (hi.z - lo.z) * (hi.z - lo.z));
        return r;
    }

    /// P20 StaticMapTree::GetLocationInfo (ModelInstance::GetLocationInfo, WorldModel::GetLocationInfo): the WMO group
    /// under the point whose floor is the highest, its world floor and, when it has liquid, ModelInstance::GetLiquidLevel.
    struct VmapLocation {
        float floorZ = -200000.f;  // VMAP_INVALID_HEIGHT_VALUE
        const WmoGroupModel* group = nullptr;
        int32_t rootId = 0, nameSet = 0;
        std::optional<float> liquidLevel;
    };
    VmapLocation vmapLocation(const std::vector<Placement>& placements, float x, float y, float z) {
        VmapLocation best;
        const Vec3 p = toInternal(x, y, z);
        for (const auto& pl : placements) {
            if (p.x < pl.lo.x || p.x > pl.hi.x || p.y < pl.lo.y || p.y > pl.hi.y || p.z < pl.lo.z || p.z > pl.hi.z) continue;
            auto& r = rootModel(pl.path);
            if (r.models.empty()) continue;
            const Vec3 local = pl.rotation.mulTransposed({p.x - pl.origin.x, p.y - pl.origin.y, p.z - pl.origin.z});
            const Vec3 downV = pl.rotation.mulTransposed({0.f, 0.f, -1.f});
            const LocalCollisionVec3 down{downV.x, downV.y, downV.z};
            const LocalCollisionVec3 origin{local.x - down.x * 0.1f, local.y - down.y * 0.1f, local.z - down.z * 0.1f};
            // WModelAreaCallback over the groups (the group tree's order is the groups' here).
            float zDist = r.extent;
            const WmoGroupModel* hit[3] = {nullptr, nullptr, nullptr};
            for (const auto& g : r.models) {
                float groupZ = 0;
                const auto result = wmoInsideObject(g, origin, down, groupZ);
                if (result == kOutOfBounds) continue;
                if (result != kMaybeInside) {
                    if (groupZ < zDist) { zDist = groupZ; hit[result] = &g; }
                } else hit[kMaybeInside] = &g;
            }
            const WmoGroupModel* group = hit[kInside] ? hit[kInside] : (hit[kMaybeInside] && hit[kAbove]) ? hit[kMaybeInside] : nullptr;
            if (!group) continue;
            const Vec3 ground{local.x + down.x * zDist, local.y + down.y * zDist, local.z + down.z * zDist};
            const float worldZ = pl.rotation.mul(ground).z + pl.origin.z;
            if (!(best.floorZ < worldZ)) continue;
            best.floorZ = worldZ;
            best.group = group;
            best.rootId = r.rootId;
            best.nameSet = pl.nameSet;
            best.liquidLevel.reset();
            float level = 0;
            if (wmoLiquidHeight(*group, local, level)) best.liquidLevel = pl.rotation.mul({local.x, local.y, level}).z + pl.origin.z;
        }
        return best;
    }

    /// P20 AreaTableEntry::LiquidTypeOverride of the area (or its zone) for a LiquidType of `type`: 0 for none.
    uint32_t liquidOverride(uint32_t area, uint32_t type) const {
        if (type > 3) return 0;
        const auto own = tables.areaLiquidOverride.find(area);
        uint32_t over = own == tables.areaLiquidOverride.end() ? 0u : own->second[type];
        if (!over)
            if (const auto zone = tables.areaZone.find(area); zone != tables.areaZone.end() && zone->second)
                if (const auto z = tables.areaLiquidOverride.find(zone->second); z != tables.areaLiquidOverride.end()) over = z->second[type];
        return tables.liquidKind.count(over) ? over : 0u;
    }

    /// P20 GridTerrainData::GetLiquidData (Grids/GridTerrainData.cpp:530-616) with map_extractor's tile.
    LocalLiquidData gridLiquid(uint32_t map, const Tile& t, float x, float y, float z, float collisionHeight) const {
        LocalLiquidData out;
        if (t.liquidKind.empty()) return out;
        const float fx = kMapResolution * (32 - x / kGridSize), fy = kMapResolution * (32 - y / kGridSize);
        const int R = int(fx) & (kMapResolution - 1), C = int(fy) & (kMapResolution - 1);
        const size_t cell = size_t((R >> 3) * 16 + (C >> 3));
        uint8_t type = t.liquidFlags[cell];
        uint32_t entry = t.liquidEntry[cell];
        if (const auto liq = tables.liquidKind.find(entry); liq != tables.liquidKind.end()) {
            type &= kLocalLiquidTypeDarkWater;
            uint32_t typeIdx = liq->second;
            if (entry < 21) {
                const int lx = int(16 * (32 - x / kGridSize)) & 15, ly = int(16 * (32 - y / kGridSize)) & 15;
                if (const uint32_t over = liquidOverride(t.area[size_t(lx * 16 + ly)], typeIdx)) { entry = over; typeIdx = tables.liquidKind.at(over); }
            }
            type = uint8_t(type | (1u << typeIdx));
        }
        if (!type) return out;
        // The liquid map: the shown squares' rectangle (one vertex wider), CONF_use_minHeight on the squares not shown.
        if (R < t.liquidMinRow || R > t.liquidMaxRow + 1 || C < t.liquidMinCol || C > t.liquidMaxCol + 1) return out;
        float level = t.liquidKind[size_t(R * 128 + C)] ? t.liquidV9[size_t(R * 129 + C)] : -500.f;
        if (!std::isfinite(level)) level = -500.f;
        const auto ground = height(t, x, y);
        const float groundLevel = ground ? *ground : kInvalidHeight;
        if (!(level >= groundLevel && z >= groundLevel - 0.2f)) return out;
        out.entry = (map == 530 && entry == 2) ? 15u : entry;  // MAP_OUTLAND's client hack (Map.cpp)
        out.flags = type;
        out.kind = localLiquidKind(type);
        out.level = level;
        out.depthLevel = groundLevel;
        out.status = localLiquidStatus(level, z, collisionHeight);
        return out;
    }

    /// vmap4_extractor wmo.cpp: the MOGP header's groupWMOID (data offset 56) of one group file.
    int32_t groupId(const std::string& rootPath, uint32_t index, WmoGroupBox& box) {
        if (box.groupIdRead) return box.groupId;
        box.groupIdRead = true;
        for (const auto& path : pipeline::wmoGroupCandidates(rootPath, index)) {
            const auto bytes = reader(path);
            if (bytes.empty()) continue;
            for (size_t o = 0; o + 8 <= bytes.size();) {
                const uint32_t magic = readU32(bytes, o), size = readU32(bytes, o + 4);
                if (magic == 0x4D4F4750u) { box.groupId = int32_t(readU32(bytes, o + 8 + 56)); break; }
                if (size > bytes.size()) break;
                o += 8 + size;
            }
            break;
        }
        return box.groupId;
    }

    struct VmapArea { float floorZ; int32_t rootId, nameSet, groupId; };

    /// StaticMapTree::GetAreaAndLiquidData stand-in: the WMO group whose bounding box holds the point, the highest floor.
    std::optional<VmapArea> vmapArea(const std::vector<Placement>& placements, float x, float y, float z) {
        const Vec3 p = toInternal(x, y, z);
        std::optional<VmapArea> best;
        if (wmoAreaRoots.empty()) return best;  // no WMOAreaTable rows: no WMO area to find
        for (const auto& pl : placements) {
            if (p.x < pl.lo.x || p.x > pl.hi.x || p.y < pl.lo.y || p.y > pl.hi.y || p.z < pl.lo.z || p.z > pl.hi.z) continue;
            auto& r = root(pl.path);
            if (!r.rootId || !wmoAreaRoots.count(r.rootId)) continue;
            const Vec3 local = pl.rotation.mulTransposed({p.x - pl.origin.x, p.y - pl.origin.y, p.z - pl.origin.z});
            for (uint32_t gi = 0; gi < r.groups.size(); ++gi) {
                auto& g = r.groups[gi];
                if (local.x < g.lo.x || local.x > g.hi.x || local.y < g.lo.y || local.y > g.hi.y || local.z < g.lo.z || local.z > g.hi.z)
                    continue;
                const float floorZ = pl.rotation.mul({local.x, local.y, g.lo.z}).z + pl.origin.z;
                if (best && floorZ <= best->floorZ) continue;
                best = VmapArea{floorZ, r.rootId, pl.nameSet, groupId(pl.path, gi, g)};
            }
        }
        return best;
    }

    /// GridTerrainData::getHeightFromFloat.
    static std::optional<float> height(const Tile& t, float x, float y) {
        if (t.v9.empty()) return std::nullopt;
        float fx = kMapResolution * (32 - x / kGridSize), fy = kMapResolution * (32 - y / kGridSize);
        int xi = int(fx), yi = int(fy);
        fx -= float(xi); fy -= float(yi);
        xi &= kMapResolution - 1; yi &= kMapResolution - 1;
        // GridTerrainData::isHole
        const int cellRow = xi / 8, cellCol = yi / 8, holeRow = xi % 8 / 2, holeCol = (yi - cellCol * 8) / 2;
        if (t.holes[size_t(cellRow * 16 + cellCol)] & kHoleH[holeCol] & kHoleV[holeRow]) return std::nullopt;
        const auto v9 = [&](int a, int b) { return t.v9[size_t(a * 129 + b)]; };
        const float h5 = 2 * t.v8[size_t(xi * 128 + yi)];
        float a, b, c;
        if (fx + fy < 1) {
            if (fx > fy) { const float h1 = v9(xi, yi), h2 = v9(xi + 1, yi); a = h2 - h1; b = h5 - h1 - h2; c = h1; }
            else { const float h1 = v9(xi, yi), h3 = v9(xi, yi + 1); a = h5 - h1 - h3; b = h3 - h1; c = h1; }
        } else {
            if (fx > fy) { const float h2 = v9(xi + 1, yi), h4 = v9(xi + 1, yi + 1); a = h2 + h4 - h5; b = h4 - h2; c = h5 - h4; }
            else { const float h3 = v9(xi, yi + 1), h4 = v9(xi + 1, yi + 1); a = h4 - h3; b = h3 + h4 - h5; c = h5 - h4; }
        }
        return a * fx + b * fy + c;
    }

    static int gridX(float x) { return int(32 - x / kGridSize); }  // ComputeGridCoord

    // the liquid of the square around (x, y): its kind (Tile::liquidKind) and the heights of its corners in world
    // order (min x min y, max x min y, min x max y, max x max y); a missing corner takes the others' mean
    // (TerrainBuilder's "fair approximation of lost data"). False where there is no liquid.
    bool liquidSquare(uint32_t map, float x, float y, uint8_t& kind, float corners[4]) {
        if (!reader || !directory(map) || !std::isfinite(x + y)) return false;
        const auto t = tile(map, gridX(x), gridX(y));
        if (!t || t->liquidKind.empty()) return false;
        const float fx = kMapResolution * (32 - x / kGridSize), fy = kMapResolution * (32 - y / kGridSize);
        const int R = int(fx) & 127, C = int(fy) & 127;
        kind = t->liquidKind[size_t(R * 128 + C)];
        if (!kind) return false;
        // Row R is the larger server x (fx grows as x shrinks), column C the larger server y.
        const float raw[4] = {t->liquidV9[size_t((R + 1) * 129 + C + 1)], t->liquidV9[size_t(R * 129 + C + 1)],
                              t->liquidV9[size_t((R + 1) * 129 + C)], t->liquidV9[size_t(R * 129 + C)]};
        float sum = 0; int valid = 0;
        for (float h : raw) if (std::isfinite(h)) { sum += h; ++valid; }
        if (!valid) return false;
        for (int k = 0; k < 4; ++k) corners[k] = std::isfinite(raw[k]) ? raw[k] : sum / float(valid);
        return true;
    }

    std::optional<uint32_t> areaId(uint32_t map, float x, float y, float z) {
        if (!reader || !directory(map) || !std::isfinite(x + y + z)) return std::nullopt;
        const auto t = tile(map, gridX(x), gridX(y));
        std::optional<VmapArea> vmap;
        uint32_t gridArea = 0;
        std::optional<float> gridHeight;
        if (t) {
            // GridTerrainData::getArea: x = 16 * (32 - x / SIZE), lx = (int)x & 15 (and y).
            const int lx = int(16 * (32 - x / kGridSize)) & 15, ly = int(16 * (32 - y / kGridSize)) & 15;
            gridArea = t->area[size_t(lx * 16 + ly)];
            gridHeight = height(*t, x, y);
            vmap = vmapArea(t->placements, x, y, z);
        } else {
            // A map without terrain at this spot: its WDT's global WMO (WMO-only maps), else nothing known.
            const auto* w = wdt(map);
            if (!w) return std::nullopt;
            if (w->isWMOOnly() && !w->rootWMOPath.empty() && !wmoAreaRoots.empty()) {
                Placement pl;
                pl.path = w->rootWMOPath;
                float pos[3] = {w->position[0], w->position[1], w->position[2]};
                if (pos[0] == 0.f && pos[2] == 0.f) { pos[0] = kMapHalf; pos[2] = kMapHalf; }
                pl.origin = fixCoords(pos);
                pl.rotation = placementRotation(w->rotation);
                pl.lo = {-1e9f, -1e9f, -1e9f};
                pl.hi = {1e9f, 1e9f, 1e9f};
                vmap = vmapArea({pl}, x, y, z);
            } else if (!w->isWMOOnly()) {
                return std::nullopt;  // the terrain tile is simply not in the data
            }
        }
        // Map::GetAreaInfo: no WMO area with terrain between the point and the WMO floor.
        if (vmap && gridHeight && z + 2.0f > *gridHeight && *gridHeight > vmap->floorZ) vmap.reset();
        uint32_t area = 0;
        const float mapHeight = gridHeight ? *gridHeight : -100000.f;
        // Map::GetAreaId compares against its own vmapZ = z (GetAreaInfo takes z by value).
        if (vmap && z >= z - kGroundTolerance && (z < mapHeight - kGroundTolerance || z > mapHeight)) {
            if (const auto it = wmoAreaIndex.find({vmap->rootId, vmap->nameSet, vmap->groupId}); it != wmoAreaIndex.end())
                area = it->second;
            if (!area) area = gridArea;
        } else {
            area = gridArea;
        }
        if (!area)
            if (const auto it = tables.mapLinkedZone.find(map); it != tables.mapLinkedZone.end()) area = it->second;
        if (!area) return std::nullopt;
        return area;
    }
};

LocalMapArea::LocalMapArea(LocalMapAreaTables tables, Reader reader, size_t maxTiles, bool asyncNavMesh) : impl_(std::make_unique<Impl>()) {
    impl_->tables = std::move(tables);
    impl_->reader = std::move(reader);
    impl_->maxTiles = std::max<size_t>(maxTiles, 1);
    impl_->collision = std::make_unique<LocalMapCollision>(
        std::unordered_map<uint32_t, std::string>(impl_->tables.mapDirectory.begin(), impl_->tables.mapDirectory.end()),
        impl_->reader);
    impl_->nav = std::make_unique<LocalNavMesh>(
        [this](uint32_t mapId, const LocalNavBounds& box, LocalNavGeometryData& out) { return navGeometry(mapId, box, out); },
        48, asyncNavMesh);
    impl_->nav->setGround([this](uint32_t mapId, float x, float y, float z) -> std::optional<float> {
        LocalGroundSample sample;
        sample.grid = gridHeight(mapId, x, y);
        sample.vmap = staticFloor(mapId, x, y, z + 2.f, kLocalDefaultHeightSearch);
        const float h = localSelectGroundHeight(z + 2.f, sample);
        if (h > kLocalInvalidHeight) return h;
        return std::nullopt;
    });
    impl_->collision->setObjectModels(impl_->tables.objectModels); // 4.1896
    for (const auto& w : impl_->tables.wmoAreas) {
        impl_->wmoAreaIndex[{w.rootId, w.nameSet, w.groupId}] = w.areaId;
        impl_->wmoAreaRoots.insert(w.rootId);
    }
}
// the navigation worker reads this object (navGeometry): stop it before anything else goes.
LocalMapArea::~LocalMapArea() { impl_->nav.reset(); }

std::optional<uint32_t> LocalMapArea::areaId(uint32_t mapId, float x, float y, float z) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->areaId(mapId, x, y, z);
}

std::optional<LocalAreaZone> LocalMapArea::zoneAndArea(uint32_t mapId, float x, float y, float z) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const auto area = impl_->areaId(mapId, x, y, z);
    if (!area) return std::nullopt;
    LocalAreaZone out{*area, *area};
    // Map::GetZoneAndAreaId: the area's AreaTable.zone when set.
    if (const auto it = impl_->tables.areaZone.find(*area); it != impl_->tables.areaZone.end() && it->second) out.zone = it->second;
    return out;
}

std::optional<float> LocalMapArea::gridHeight(uint32_t mapId, float x, float y) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->reader || !impl_->directory(mapId) || !std::isfinite(x + y)) return std::nullopt;
    const auto t = impl_->tile(mapId, Impl::gridX(x), Impl::gridX(y));
    return t ? Impl::height(*t, x, y) : std::nullopt;
}

std::optional<float> LocalMapArea::staticHit(uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2,
                                             bool ignoreM2) {
    return impl_->collision->firstHit(mapId, x1, y1, z1, x2, y2, z2, ignoreM2);
}
std::optional<bool> LocalMapArea::lineOfSight(uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2,
                                              bool ignoreM2) {
    return impl_->collision->lineOfSight(mapId, x1, y1, z1, x2, y2, z2, ignoreM2);
}
std::optional<float> LocalMapArea::staticFloor(uint32_t mapId, float x, float y, float z, float maxSearch) {
    return impl_->collision->staticFloor(mapId, x, y, z, maxSearch);
}
LocalStraightPath LocalMapArea::straightPath(uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2,
                                             float step) {
    const auto ground = [&](float x, float y, float z) -> std::optional<float> {
        LocalGroundSample sample;
        sample.grid = gridHeight(mapId, x, y);
        sample.vmap = staticFloor(mapId, x, y, z, kLocalDefaultHeightSearch);
        const float h = localSelectGroundHeight(z, sample);
        if (h > kLocalInvalidHeight) return h;
        return std::nullopt;
    };
    const auto blocked = [&](float ax, float ay, float az, float bx, float by, float bz) -> std::optional<bool> {
        const auto sight = lineOfSight(mapId, ax, ay, az, bx, by, bz, false);
        if (!sight) return std::nullopt;
        return !*sight;
    };
    return localStraightPath(x1, y1, z1, x2, y2, z2, ground, blocked, step);
}
LocalMapCollision& LocalMapArea::collision() { return *impl_->collision; }

LocalNavPath LocalMapArea::calculatePath(uint32_t mapId, float x, float y, float z, float destX, float destY, float destZ,
                                         const LocalNavPathOptions& options) {
    return impl_->nav->calculatePath(mapId, x, y, z, destX, destY, destZ, options);
}
size_t LocalMapArea::pumpNavMesh(double budgetMs) { return impl_->nav->pump(budgetMs); }
uint16_t LocalMapArea::navTerrainAt(uint32_t mapId, float x, float y, float z) {
    uint8_t kind = 0;
    float corners[4];
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->liquidSquare(mapId, x, y, kind, corners)) return 0;
    const float level = std::max({corners[0], corners[1], corners[2], corners[3]});
    if (z > level) return 0;
    return (kind == 3 || kind == 4) ? 0x02 : 0x08;  // GetNavTerrain: MAGMA / SLIME -> NAV_MAGMA, else NAV_WATER
}
// P20 Map::GetFullTerrainStatusForPosition (Maps/Map.cpp:1396-1534), its floor and liquid part.
LocalLiquidData LocalMapArea::liquidData(uint32_t mapId, float x, float y, float z, float collisionHeight) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto& m = *impl_;
    if (!m.reader || !m.directory(mapId) || !std::isfinite(x + y + z)) return {};
    const auto t = m.tile(mapId, Impl::gridX(x), Impl::gridX(y));
    // StaticMapTree::GetAreaAndLiquidData: the tile's WMO placements, or a WMO-only map's global WMO (its WDT).
    Impl::VmapLocation vmap;
    if (t) vmap = m.vmapLocation(t->placements, x, y, z);
    else if (const auto* w = m.wdt(mapId); w && w->isWMOOnly() && !w->rootWMOPath.empty()) {
        Placement pl;
        pl.path = w->rootWMOPath;
        float pos[3] = {w->position[0], w->position[1], w->position[2]};
        if (pos[0] == 0.f && pos[2] == 0.f) { pos[0] = kMapHalf; pos[2] = kMapHalf; }
        pl.origin = fixCoords(pos);
        pl.rotation = placementRotation(w->rotation);
        pl.lo = {-1e9f, -1e9f, -1e9f};
        pl.hi = {1e9f, 1e9f, 1e9f};
        vmap = m.vmapLocation({pl}, x, y, z);
    }
    float gridMapHeight = kInvalidHeight;
    uint32_t gridArea = 0;
    if (t) {
        if (const auto h = Impl::height(*t, x, y)) gridMapHeight = *h;
        const int lx = int(16 * (32 - x / kGridSize)) & 15, ly = int(16 * (32 - y / kGridSize)) & 15;
        gridArea = t->area[size_t(lx * 16 + ly)];
    }
    // The floor: the grid's, or the vmap's when the point is on it and below the grid (or the vmap floor is higher).
    const bool wmo = vmap.group && vmap.floorZ > kInvalidHeight && z >= vmap.floorZ - kGroundTolerance &&
                     (z < gridMapHeight - kGroundTolerance || vmap.floorZ > gridMapHeight);
    bool useGridLiquid = true;
    uint32_t area = gridArea;
    if (wmo) {
        if (const auto it = m.wmoAreaIndex.find({vmap.rootId, vmap.nameSet, vmap.group->groupId}); it != m.wmoAreaIndex.end() && it->second)
            area = it->second;
        useGridLiquid = !(vmap.group->mogpFlags & 0x2000u);  // IsInWMOInterior
    }
    if (!area)
        if (const auto it = m.tables.mapLinkedZone.find(mapId); it != m.tables.mapLinkedZone.end()) area = it->second;
    LocalLiquidData out;
    // The WMO group's liquid above its floor, with the area's (or its zone's) LiquidTypeOverride.
    if (wmo && vmap.liquidLevel && *vmap.liquidLevel > vmap.floorZ) {
        uint32_t liquidType = vmap.group->liquidType;
        if (mapId == 530 && liquidType == 2) liquidType = 15;  // MAP_OUTLAND
        uint32_t flagType = 0;
        if (const auto it = m.tables.liquidKind.find(liquidType); it != m.tables.liquidKind.end()) flagType = it->second;
        if (liquidType && liquidType < 21)
            if (const uint32_t over = m.liquidOverride(area, flagType)) { liquidType = over; flagType = m.tables.liquidKind.at(over); }
        out.level = *vmap.liquidLevel;
        out.depthLevel = vmap.floorZ;
        out.entry = liquidType;
        out.flags = uint8_t(1u << flagType);
        out.kind = localLiquidKind(out.flags);
        out.status = localLiquidStatus(out.level, z, collisionHeight);
    }
    // The grid's liquid where the group is no WMO interior and its level is above the WMO floor.
    if (t && useGridLiquid) {
        const auto grid = m.gridLiquid(mapId, *t, x, y, z, collisionHeight);
        if (grid.status != kLocalLiquidNoWater && (!wmo || grid.level > vmap.floorZ)) out = grid;
    }
    return out;
}
LocalNavMesh& LocalMapArea::navMesh() { return *impl_->nav; }

bool LocalMapArea::navGeometry(uint32_t mapId, const LocalNavBounds& box, LocalNavGeometryData& out) {
    bool known = false;
    // The terrain: GridTerrainData's V9 corners and V8 centres, a square of 533.3333 / 128 yd, four triangles each
    // (TerrainBuilder::loadMap's TOP/RIGHT/LEFT/BOTTOM fan around the centre). A square whose centre is a hole is left out.
    constexpr float kSquare = kGridSize / 128.f;
    constexpr float kOrigin = -32.f * kGridSize;
    const int i0 = int(std::floor((box.minX - kOrigin) / kSquare)), i1 = int(std::ceil((box.maxX - kOrigin) / kSquare));
    const int j0 = int(std::floor((box.minY - kOrigin) / kSquare)), j1 = int(std::ceil((box.maxY - kOrigin) / kSquare));
    if ((i1 - i0) > 512 || (j1 - j0) > 512) return false;
    const int nx = i1 - i0 + 1;
    std::vector<int> corner(size_t(nx) * size_t(j1 - j0 + 1), -1);
    const auto vertex = [&](float x, float y, float z) {
        out.verts.insert(out.verts.end(), {x, y, z});
        return int(out.verts.size() / 3 - 1);
    };
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            const float x = kOrigin + float(i) * kSquare, y = kOrigin + float(j) * kSquare;
            if (const auto h = gridHeight(mapId, x, y)) corner[size_t(j - j0) * size_t(nx) + size_t(i - i0)] = vertex(x, y, *h);
        }
    for (int j = j0; j < j1; ++j)
        for (int i = i0; i < i1; ++i) {
            const float cx = kOrigin + (float(i) + .5f) * kSquare, cy = kOrigin + (float(j) + .5f) * kSquare;
            const auto h = gridHeight(mapId, cx, cy);
            // TerrainBuilder::loadMap's per-square choice between the terrain and the liquid.
            uint8_t kind = 0;
            float lh[4] = {0, 0, 0, 0};
            bool useLiquid;
            {
                std::lock_guard<std::mutex> lock(impl_->mutex);
                useLiquid = impl_->liquidSquare(mapId, cx, cy, kind, lh);
            }
            bool useTerrain = h.has_value();
            if (useLiquid && kind == 5) { useLiquid = false; useTerrain = false; }  // dark water: neither
            const int a = corner[size_t(j - j0) * size_t(nx) + size_t(i - i0)], b = corner[size_t(j - j0) * size_t(nx) + size_t(i + 1 - i0)];
            const int d = corner[size_t(j + 1 - j0) * size_t(nx) + size_t(i - i0)], e = corner[size_t(j + 1 - j0) * size_t(nx) + size_t(i + 1 - i0)];
            if (useTerrain && useLiquid) {
                const float lMin = std::min({lh[0], lh[1], lh[2], lh[3]}), lMax = std::max({lh[0], lh[1], lh[2], lh[3]});
                float tMin = *h, tMax = *h;
                for (int v : {a, b, d, e}) if (v >= 0) { tMin = std::min(tMin, out.verts[size_t(v) * 3 + 2]); tMax = std::max(tMax, out.verts[size_t(v) * 3 + 2]); }
                if (lMin > tMax) useTerrain = false;  // terrain under the liquid
                if (tMin > lMax) useLiquid = false;   // liquid under the terrain
            }
            if (h) known = true;
            if (useTerrain) {
                const int c = vertex(cx, cy, *h);
                const auto tri = [&](int p, int q) { if (p >= 0 && q >= 0) out.tris.insert(out.tris.end(), {c, p, q}); };
                tri(a, b); tri(b, e); tri(e, d); tri(d, a);
            }
            if (useLiquid) {
                known = true;
                const float x0 = kOrigin + float(i) * kSquare, y0 = kOrigin + float(j) * kSquare;
                const int la = vertex(x0, y0, lh[0]), lb = vertex(x0 + kSquare, y0, lh[1]);
                const int ld = vertex(x0, y0 + kSquare, lh[2]), le = vertex(x0 + kSquare, y0 + kSquare, lh[3]);
                // MAP_LIQUID_TYPE_WATER / OCEAN -> NAV_WATER, MAGMA -> NAV_MAGMA, SLIME -> NAV_SLIME.
                const unsigned char area = kind == 3 ? 0x02 : kind == 4 ? 0x04 : 0x08;
                out.liquidTris.insert(out.liquidTris.end(), {la, lb, le, la, le, ld});
                out.liquidAreas.insert(out.liquidAreas.end(), {area, area});
            }
        }
    // The static collision of each ADT the box touches, the triangles whose bounds meet the box.
    const auto gridOf = [](float v) { return std::clamp(int(32 - v / kGridSize), 0, 63); };
    const int gx0 = gridOf(box.maxX), gx1 = gridOf(box.minX), gy0 = gridOf(box.maxY), gy1 = gridOf(box.minY);
    for (int gx = gx0; gx <= gx1; ++gx)
        for (int gy = gy0; gy <= gy1; ++gy) {
            const auto t = impl_->collision->tile(mapId, uint32_t(gy), uint32_t(gx));
            if (!t) continue;
            known = true;
            std::unordered_map<uint32_t, int> remap;
            for (const auto& tr : t->triangles) {
                const auto& p = t->vertices[tr.a]; const auto& q = t->vertices[tr.b]; const auto& r = t->vertices[tr.c];
                if (std::max({p.x, q.x, r.x}) < box.minX || std::min({p.x, q.x, r.x}) > box.maxX ||
                    std::max({p.y, q.y, r.y}) < box.minY || std::min({p.y, q.y, r.y}) > box.maxY) continue;
                int ids[3];
                const uint32_t src[3] = {tr.a, tr.b, tr.c};
                for (int k = 0; k < 3; ++k) {
                    auto [it, fresh] = remap.emplace(src[k], 0);
                    if (fresh) { const auto& v = t->vertices[src[k]]; it->second = vertex(v.x, v.y, v.z); }
                    ids[k] = it->second;
                }
                out.tris.insert(out.tris.end(), {ids[0], ids[1], ids[2]});
            }
        }
    return known && (!out.tris.empty() || !out.liquidTris.empty());
}

size_t LocalMapArea::residentTiles() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->tiles.size();
}
size_t LocalMapArea::residentBytes() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    size_t total = 0;
    for (const auto& [k, v] : impl_->tiles) total += v.first->bytes();
    return total;
}

LocalMapAreaTables localMapAreaTablesFromDbc(const LocalMapAreaDbcRows& rows) {
    LocalMapAreaTables t;
    if (rows.mapRows && rows.mapU32 && rows.mapString)
        for (uint32_t r = 0, n = rows.mapRows(); r < n; ++r) {
            const uint32_t id = rows.mapU32(r, 0);
            t.mapDirectory[id] = rows.mapString(r, 1);
            if (const uint32_t linked = rows.mapU32(r, 22)) t.mapLinkedZone[id] = linked;
        }
    if (rows.areaRows && rows.areaU32)
        for (uint32_t r = 0, n = rows.areaRows(); r < n; ++r) {
            if (const uint32_t zone = rows.areaU32(r, 2)) t.areaZone[rows.areaU32(r, 0)] = zone;
            // P20 AreaTableEntry::LiquidTypeOverride[4] (fields 29-32).
            const std::array<uint32_t, 4> over{rows.areaU32(r, 29), rows.areaU32(r, 30), rows.areaU32(r, 31), rows.areaU32(r, 32)};
            if (over[0] || over[1] || over[2] || over[3]) t.areaLiquidOverride[rows.areaU32(r, 0)] = over;
        }
    if (rows.wmoAreaRows && rows.wmoAreaU32)
        for (uint32_t r = 0, n = rows.wmoAreaRows(); r < n; ++r)
            t.wmoAreas.push_back({int32_t(rows.wmoAreaU32(r, 1)), int32_t(rows.wmoAreaU32(r, 2)), int32_t(rows.wmoAreaU32(r, 3)),
                                  rows.wmoAreaU32(r, 10)});
    if (rows.objectDisplayRows && rows.objectDisplayU32 && rows.objectDisplayString)
        for (uint32_t r = 0, n = rows.objectDisplayRows(); r < n; ++r)
            if (auto path = rows.objectDisplayString(r, 1); !path.empty()) t.objectModels[rows.objectDisplayU32(r, 0)] = std::move(path);
    if (rows.liquidTypeRows && rows.liquidTypeU32)  // 4.1899 map_extractor's LiqType: LiquidType.dbc field 3
        for (uint32_t r = 0, n = rows.liquidTypeRows(); r < n; ++r) t.liquidKind[rows.liquidTypeU32(r, 0)] = uint8_t(rows.liquidTypeU32(r, 3) & 3);
    return t;
}

} // namespace wowee::game
