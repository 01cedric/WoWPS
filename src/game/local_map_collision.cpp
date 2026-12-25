// the realm's static collision at runtime (include/game/local_map_collision.hpp).
#include "game/local_map_collision.hpp"

#include "pipeline/adt_loader.hpp"
#include "pipeline/m2_loader.hpp"
#include "pipeline/wmo_group_path.hpp"
#include "pipeline/wmo_loader.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <list>
#include <mutex>
#include <set>

namespace wowee::game {
namespace {

constexpr float kGridSize = 533.33333f;        // SIZE_OF_GRIDS
constexpr float kMapHalf = 32.f * kGridSize;   // the vmap internal origin offset
constexpr float kPi = 3.14159265358979323846f;
using Vec3 = LocalCollisionVec3;

struct Mat3 {
    float m[3][3]{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Vec3 operator*(const Vec3& v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    Mat3 operator*(const Mat3& b) const {
        Mat3 r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) r.m[i][j] = m[i][0] * b.m[0][j] + m[i][1] * b.m[1][j] + m[i][2] * b.m[2][j];
        return r;
    }
};
/// G3D::Matrix3::fromEulerAnglesZYX(yaw, pitch, roll) = Rz(yaw) Ry(pitch) Rx(roll), built by ModelPosition::init from the
/// placement rotation (y, x, z) in degrees.
Mat3 placementRotation(const float rotation[3]) {
    const float yaw = kPi * rotation[1] / 180.f, pitch = kPi * rotation[0] / 180.f, roll = kPi * rotation[2] / 180.f;
    Mat3 z, y, x;
    float c = std::cos(yaw), s = std::sin(yaw);
    z.m[0][0] = c; z.m[0][1] = -s; z.m[1][0] = s; z.m[1][1] = c;
    c = std::cos(pitch); s = std::sin(pitch);
    y.m[0][0] = c; y.m[0][2] = s; y.m[2][0] = -s; y.m[2][2] = c;
    c = std::cos(roll); s = std::sin(roll);
    x.m[1][1] = c; x.m[1][2] = -s; x.m[2][1] = s; x.m[2][2] = c;
    return z * (y * x);
}
/// G3D::Quat::toRotationMatrix for a unit quaternion (x, y, z, w).
Mat3 quatRotation(float x, float y, float z, float w) {
    const float n = std::sqrt(x * x + y * y + z * z + w * w);
    if (n > 0.f) { x /= n; y /= n; z /= n; w /= n; }
    Mat3 r;
    r.m[0][0] = 1 - 2 * (y * y + z * z); r.m[0][1] = 2 * (x * y - z * w); r.m[0][2] = 2 * (x * z + y * w);
    r.m[1][0] = 2 * (x * y + z * w); r.m[1][1] = 1 - 2 * (x * x + z * z); r.m[1][2] = 2 * (y * z - x * w);
    r.m[2][0] = 2 * (x * z - y * w); r.m[2][1] = 2 * (y * z + x * w); r.m[2][2] = 1 - 2 * (x * x + y * y);
    return r;
}
/// wmo.h fixCoords(v) = (v.z, v.x, v.y): ADT placement space -> the vmap internal space.
Vec3 fixCoords(float x, float y, float z) { return {z, x, y}; }
/// The inverse of VMapManager2::convertPositionToInternalRep: internal (mid - x, mid - y, z) -> server.
Vec3 toServer(const Vec3& v) { return {kMapHalf - v.x, kMapHalf - v.y, v.z}; }

uint32_t readU32(const std::vector<uint8_t>& d, size_t o) {
    uint32_t v = 0;
    if (o + 4 <= d.size()) std::memcpy(&v, d.data() + o, 4);
    return v;
}
std::string lower(std::string s) {
    for (auto& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

/// One model's collision mesh in its own (vmap model) space, and for a WMO its doodads.
struct Mesh {
    std::vector<Vec3> vertices;
    std::vector<uint32_t> indices;  // 3 per triangle
    struct Doodad { std::string path; Vec3 position; Mat3 rotation; float scale = 1.f; };
    std::vector<Doodad> doodads;
    struct Set { uint32_t start = 0, count = 0; };
    std::vector<Set> sets;
    size_t bytes() const { return vertices.size() * sizeof(Vec3) + indices.size() * 4 + doodads.size() * sizeof(Doodad); }
};

/// One WMO group file's collision triangles (wmo.cpp:396-416) appended to `out`; false when the group carries none or
/// WMOGroup::ShouldSkip drops it.
bool appendGroup(const std::vector<uint8_t>& data, const std::vector<uint8_t>& groupNames, Mesh& out) {
    const uint8_t* mopy = nullptr; size_t mopySize = 0;
    const uint8_t* movi = nullptr; size_t moviSize = 0;
    const uint8_t* movt = nullptr; size_t movtSize = 0;
    for (size_t at = 0; at + 8 <= data.size();) {
        const uint32_t magic = readU32(data, at), size = readU32(data, at + 4);
        at += 8;
        if (size > data.size() - at) return false;
        if (magic == 0x4D4F4750u) {  // MOGP: a 0x44-byte header, then its own chunk stream
            if (at + 0x44 > data.size()) return false;
            const uint32_t nameOffset = readU32(data, at), flags = readU32(data, at + 8);
            if (flags & 0x80u) return false;        // unreachable
            if (flags & 0x4000000u) return false;   // antiportal
            if (nameOffset < groupNames.size()) {
                const char* name = reinterpret_cast<const char*>(groupNames.data() + nameOffset);
                if (std::string(name, strnlen(name, groupNames.size() - nameOffset)) == "antiportal") return false;
            }
            at += 0x44;
            continue;
        }
        if (magic == 0x4D4F5059u) { mopy = data.data() + at; mopySize = size; }        // MOPY
        else if (magic == 0x4D4F5649u) { movi = data.data() + at; moviSize = size; }   // MOVI
        else if (magic == 0x4D4F5654u) { movt = data.data() + at; movtSize = size; }   // MOVT
        at += size;
    }
    if (!mopy || !movi || !movt || movtSize % 12) return false;
    const size_t triangles = std::min(mopySize / 2, moviSize / 6), count = movtSize / 12;
    const uint32_t base = uint32_t(out.vertices.size());
    bool any = false;
    for (size_t i = 0; i < triangles; ++i) {
        const uint8_t flags = mopy[2 * i], material = mopy[2 * i + 1];
        const bool render = (flags & 0x20) && !(flags & 0x04);  // WMO_MATERIAL_RENDER without WMO_MATERIAL_DETAIL
        if (!((flags & 0x08) || render || material == 0xFF)) continue;
        uint16_t idx[3];
        std::memcpy(idx, movi + i * 6, 6);
        if (idx[0] >= count || idx[1] >= count || idx[2] >= count) continue;
        for (const auto k : idx) out.indices.push_back(base + k);
        any = true;
    }
    if (!any) return false;
    out.vertices.resize(base + count);
    for (size_t i = 0; i < count; ++i) {
        float v[3];
        std::memcpy(v, movt + i * 12, 12);
        out.vertices[base + i] = {v[0], v[1], v[2]};  // MOVT goes through unchanged (wmo.cpp:368)
    }
    return true;
}

} // namespace

struct LocalMapCollision::Impl {
    std::unordered_map<uint32_t, std::string> directory;
    Reader reader;
    size_t maxTiles = 6, maxModels = 256;
    mutable std::mutex mutex;

    using Key = uint64_t;
    std::list<Key> tileLru;
    std::unordered_map<Key, std::pair<std::shared_ptr<const LocalCollisionTile>, std::list<Key>::iterator>> tiles;
    std::set<Key> missing;
    std::list<std::string> modelLru;
    std::unordered_map<std::string, std::pair<std::shared_ptr<const Mesh>, std::list<std::string>::iterator>> models;

    // the dynamic tree's models: display id -> model path, and each model's triangles in its own space.
    std::unordered_map<uint32_t, std::string> objectModels;
    std::list<uint32_t> objectLru;
    std::unordered_map<uint32_t, std::pair<std::shared_ptr<const LocalCollisionTile>, std::list<uint32_t>::iterator>> objects;

    std::shared_ptr<const LocalCollisionTile> objectModel(uint32_t displayId) {
        if (const auto it = objects.find(displayId); it != objects.end()) {
            objectLru.splice(objectLru.begin(), objectLru, it->second.second);
            return it->second.first;
        }
        const auto path = objectModels.find(displayId);
        if (path == objectModels.end() || path->second.size() < 4 || !reader) return nullptr;
        const std::string ext = lower(path->second.substr(path->second.size() - 4));
        if (ext == ".mdl") return nullptr;  // gameobject_extract.cpp: .mdl models are not extracted
        const bool isWmo = ext == ".wmo";
        // ExtractSingleWmo: the groups alone (the WorldModel a game object acquires carries no doodads).
        auto mesh = isWmo ? wmo(path->second) : m2(path->second);
        auto t = std::make_shared<LocalCollisionTile>();
        t->vertices = mesh->vertices;
        const uint32_t flags = isWmo ? 0u : kLocalCollisionFromM2;
        for (size_t i = 0; i + 2 < mesh->indices.size(); i += 3)
            t->triangles.push_back({mesh->indices[i], mesh->indices[i + 1], mesh->indices[i + 2], flags});
        t->buildTree();
        std::shared_ptr<const LocalCollisionTile> out = t;
        objects.emplace(displayId, std::make_pair(out, objectLru.insert(objectLru.begin(), displayId)));
        while (objects.size() > maxModels) { objects.erase(objectLru.back()); objectLru.pop_back(); }
        return out;
    }

    static Key key(uint32_t map, uint32_t a, uint32_t b) { return (uint64_t(map) << 16) | (uint64_t(a) << 8) | b; }

    std::shared_ptr<const Mesh> cached(const std::string& k) {
        const auto it = models.find(k);
        if (it == models.end()) return nullptr;
        modelLru.splice(modelLru.begin(), modelLru, it->second.second);
        return it->second.first;
    }
    std::shared_ptr<const Mesh> store(const std::string& k, Mesh mesh) {
        auto ptr = std::make_shared<const Mesh>(std::move(mesh));
        models.emplace(k, std::make_pair(ptr, modelLru.insert(modelLru.begin(), k)));
        while (models.size() > maxModels) { models.erase(modelLru.back()); modelLru.pop_back(); }
        return ptr;
    }

    std::shared_ptr<const Mesh> wmo(const std::string& path) {
        const std::string k = "w:" + lower(path);
        if (auto hit = cached(k)) return hit;
        Mesh mesh;
        if (const auto bytes = reader(path); !bytes.empty()) {
            const auto root = pipeline::WMOLoader::load(bytes);
            for (uint32_t g = 0; g < root.nGroups && g < 4096; ++g)
                for (const auto& candidate : pipeline::wmoGroupCandidates(path, g)) {
                    const auto group = reader(candidate);
                    if (group.empty()) continue;
                    appendGroup(group, root.groupNameRaw, mesh);
                    break;
                }
            for (const auto& d : root.doodads) {
                const auto name = root.doodadNames.find(d.nameIndex);
                if (name == root.doodadNames.end() || name->second.empty()) { mesh.doodads.push_back({}); continue; }
                mesh.doodads.push_back({name->second, {d.position.x, d.position.y, d.position.z},
                                        quatRotation(d.rotation.x, d.rotation.y, d.rotation.z, d.rotation.w), d.scale});
            }
            for (const auto& s : root.doodadSets) mesh.sets.push_back({s.startIndex, s.count});
        }
        return store(k, std::move(mesh));
    }

    std::shared_ptr<const Mesh> m2(const std::string& path) {
        const std::string file = pipeline::modelPathToM2(path);
        const std::string k = "m:" + lower(file);
        if (auto hit = cached(k)) return hit;
        Mesh mesh;
        if (const auto bytes = reader(file); !bytes.empty()) {
            // model.cpp:47-66 / 118-122: the bounding (collision) mesh. Model::open applies fixCoordSystem (x, z, -y) and
            // ConvertToVMAPModel writes (x, -z, y) of that - the two cancel, so the vmap model space is the M2's own.
            const auto model = pipeline::M2Loader::load(bytes);
            mesh.vertices.reserve(model.collisionVertices.size());
            for (const auto& v : model.collisionVertices) mesh.vertices.push_back({v.x, v.y, v.z});
            for (size_t i = 0; i + 2 < model.collisionIndices.size(); i += 3) {
                const uint32_t a = model.collisionIndices[i], b = model.collisionIndices[i + 1], c = model.collisionIndices[i + 2];
                if (a >= mesh.vertices.size() || b >= mesh.vertices.size() || c >= mesh.vertices.size()) continue;
                mesh.indices.insert(mesh.indices.end(), {a, b, c});
            }
        }
        return store(k, std::move(mesh));
    }

    /// One placement's triangles into the tile: internal = rotation * (scale * v) + origin, then into server space.
    static void bake(LocalCollisionTile& t, const Mesh& mesh, const Mat3& rotation, const Vec3& origin, float scale,
                     uint32_t flags) {
        if (mesh.indices.empty() || t.triangles.size() + mesh.indices.size() / 3 > kLocalCollisionMaxTriangles) return;
        const uint32_t base = uint32_t(t.vertices.size());
        for (const auto& v : mesh.vertices) t.vertices.push_back(toServer(rotation * (v * scale) + origin));
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
            t.triangles.push_back({base + mesh.indices[i], base + mesh.indices[i + 1], base + mesh.indices[i + 2], flags});
    }

    std::shared_ptr<const LocalCollisionTile> tile(uint32_t map, uint32_t a, uint32_t b) {
        if (a > 63 || b > 63 || !reader) return nullptr;
        const auto dir = directory.find(map);
        if (dir == directory.end() || dir->second.empty()) return nullptr;
        const Key k = key(map, a, b);
        if (const auto it = tiles.find(k); it != tiles.end()) {
            tileLru.splice(tileLru.begin(), tileLru, it->second.second);
            return it->second.first;
        }
        if (missing.count(k)) return nullptr;
        const auto bytes = reader("World\\Maps\\" + dir->second + "\\" + dir->second + "_" + std::to_string(a) + "_" +
                                  std::to_string(b) + ".adt");
        const auto terrain = bytes.empty() ? pipeline::ADTTerrain{} : pipeline::ADTLoader::load(bytes);
        if (!terrain.isLoaded()) {
            if (missing.size() > 4096) missing.clear();
            missing.insert(k);
            return nullptr;
        }
        auto t = std::make_shared<LocalCollisionTile>();
        t->mapId = map; t->tileX = b; t->tileY = a;
        for (const auto& p : terrain.wmoPlacements) {
            if (p.nameId >= terrain.wmoNames.size()) continue;
            const auto mesh = wmo(terrain.wmoNames[p.nameId]);
            // wmo.cpp:560-573: the world-spawn case and fixCoords on the position.
            float px = p.position[0], pz = p.position[2];
            if (px == 0.f && pz == 0.f) { px = kMapHalf; pz = kMapHalf; }
            const Vec3 origin = fixCoords(px, p.position[1], pz);
            const Mat3 rotation = placementRotation(p.rotation);
            bake(*t, *mesh, rotation, origin, 1.f, 0);
            // model.cpp:181-262 Doodad::ExtractSet: the placement's doodad set (MOD_M2 instances).
            if (p.doodadSet < mesh->sets.size()) {
                const auto& set = mesh->sets[p.doodadSet];
                for (uint32_t i = set.start; i < set.start + set.count && i < mesh->doodads.size(); ++i) {
                    const auto& d = mesh->doodads[i];
                    if (d.path.empty()) continue;
                    const auto doodad = m2(d.path);
                    bake(*t, *doodad, rotation * d.rotation, rotation * d.position + origin, d.scale, kLocalCollisionFromM2);
                }
            }
        }
        for (const auto& p : terrain.doodadPlacements) {
            if (p.nameId >= terrain.doodadNames.size()) continue;
            const auto mesh = m2(terrain.doodadNames[p.nameId]);
            // model.cpp:155-160: Scale / 1024 and fixCoords on the position.
            bake(*t, *mesh, placementRotation(p.rotation), fixCoords(p.position[0], p.position[1], p.position[2]),
                 float(p.scale) / 1024.f, kLocalCollisionFromM2);
        }
        t->buildTree();
        std::shared_ptr<const LocalCollisionTile> out = t;
        tiles.emplace(k, std::make_pair(out, tileLru.insert(tileLru.begin(), k)));
        while (tiles.size() > maxTiles) { tiles.erase(tileLru.back()); tileLru.pop_back(); }
        return out;
    }

    static int grid(float v) { return int(32 - v / kGridSize); }  // ComputeGridCoord

    /// The nearest hit over every ADT the segment's 2D footprint crosses; nothing when none of them is in the data.
    std::optional<float> nearest(uint32_t map, const Vec3& p1, const Vec3& p2, bool stopAtFirst, bool ignoreM2) {
        if (!reader || !directory.count(map)) return std::nullopt;
        const Vec3 delta = p2 - p1;
        const float maxDist = std::sqrt(localCollisionDot(delta, delta));
        if (!std::isfinite(maxDist) || !std::isfinite(p1.x + p1.y + p1.z)) return std::nullopt;
        if (maxDist < 1e-10f) return maxDist;
        const Vec3 dir = delta * (1.f / maxDist);
        const int gx0 = std::clamp(std::min(grid(p1.x), grid(p2.x)), 0, 63), gx1 = std::clamp(std::max(grid(p1.x), grid(p2.x)), 0, 63);
        const int gy0 = std::clamp(std::min(grid(p1.y), grid(p2.y)), 0, 63), gy1 = std::clamp(std::max(grid(p1.y), grid(p2.y)), 0, 63);
        if ((gx1 - gx0 + 1) * (gy1 - gy0 + 1) > 16) return std::nullopt;  // a segment across a continent: not asked
        bool known = false;
        float best = maxDist;
        for (int gx = gx0; gx <= gx1; ++gx)
            for (int gy = gy0; gy <= gy1; ++gy) {
                // The cell's server-space rectangle; skip it when the segment's footprint misses it.
                const float xHi = (32 - gx) * kGridSize, xLo = xHi - kGridSize, yHi = (32 - gy) * kGridSize, yLo = yHi - kGridSize;
                float tmin = 0.f, tmax = maxDist;
                bool miss = false;
                for (int axis = 0; axis < 2 && !miss; ++axis) {
                    const float o = axis ? p1.y : p1.x, d = axis ? dir.y : dir.x, lo = axis ? yLo : xLo, hi = axis ? yHi : xHi;
                    if (std::fabs(d) < 1e-9f) { miss = o < lo || o > hi; continue; }
                    float t1 = (lo - o) / d, t2 = (hi - o) / d;
                    if (t1 > t2) std::swap(t1, t2);
                    tmin = std::max(tmin, t1); tmax = std::min(tmax, t2);
                    miss = tmin > tmax;
                }
                if (miss) continue;
                const auto t = tile(map, uint32_t(gy), uint32_t(gx));
                if (!t) continue;
                known = true;
                float distance = best;
                if (t->intersectRay(p1, dir, distance, stopAtFirst, ignoreM2) && distance < best) {
                    best = distance;
                    if (stopAtFirst) return best;
                }
            }
        if (!known) return std::nullopt;
        return best;
    }
};

LocalMapCollision::LocalMapCollision(std::unordered_map<uint32_t, std::string> mapDirectory, Reader reader,
                                     size_t maxTiles, size_t maxModels)
    : impl_(std::make_unique<Impl>()) {
    impl_->directory = std::move(mapDirectory);
    impl_->reader = std::move(reader);
    impl_->maxTiles = std::max<size_t>(maxTiles, 1);
    impl_->maxModels = std::max<size_t>(maxModels, 1);
}
LocalMapCollision::~LocalMapCollision() = default;

std::optional<float> LocalMapCollision::firstHit(uint32_t mapId, float x1, float y1, float z1, float x2, float y2,
                                                 float z2, bool ignoreM2) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->nearest(mapId, {x1, y1, z1}, {x2, y2, z2}, false, ignoreM2);
}

std::optional<bool> LocalMapCollision::lineOfSight(uint32_t mapId, float x1, float y1, float z1, float x2, float y2,
                                                   float z2, bool ignoreM2) {
    const float dx = x2 - x1, dy = y2 - y1, dz = z2 - z1, length = std::sqrt(dx * dx + dy * dy + dz * dz);
    // MapTree.cpp:131-136: an overflowing or non-finite distance is "not in sight".
    if (!std::isfinite(length)) return false;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const auto hit = impl_->nearest(mapId, {x1, y1, z1}, {x2, y2, z2}, true, ignoreM2);
    if (!hit) return std::nullopt;
    return *hit >= length;
}

std::optional<float> LocalMapCollision::staticFloor(uint32_t mapId, float x, float y, float z, float maxSearch) {
    if (!(maxSearch > 0.f)) return std::nullopt;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const auto hit = impl_->nearest(mapId, {x, y, z}, {x, y, z - maxSearch}, false, false);
    if (!hit || *hit >= maxSearch) return std::nullopt;
    return z - *hit;
}

void LocalMapCollision::setObjectModels(std::unordered_map<uint32_t, std::string> models) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->objectModels = std::move(models);
    impl_->objects.clear();
    impl_->objectLru.clear();
}

std::optional<float> LocalMapCollision::objectHit(uint32_t displayId, float x, float y, float z, float orientation, float scale,
                                                  float x1, float y1, float z1, float x2, float y2, float z2, bool ignoreM2) {
    const Vec3 p1{x1, y1, z1}, delta = Vec3{x2, y2, z2} - p1;
    const float maxDist = std::sqrt(localCollisionDot(delta, delta));
    if (!std::isfinite(maxDist) || !std::isfinite(x + y + z + orientation) || !(scale > 0.f)) return std::nullopt;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const auto model = impl_->objectModel(displayId);
    if (!model) return std::nullopt;
    if (maxDist < 1e-10f || model->triangles.empty()) return maxDist;
    if (ignoreM2 && (model->triangles.front().flags & kLocalCollisionFromM2)) return maxDist;
    // GameObjectModel::intersectRay: into the model's space by the inverse of Rz(o), then the inverse scale.
    const float c = std::cos(orientation), s = std::sin(orientation);
    const auto inverse = [&](const Vec3& v) { return Vec3{c * v.x + s * v.y, -s * v.x + c * v.y, v.z}; };
    const Vec3 dir = delta * (1.f / maxDist);
    const Vec3 origin = inverse(p1 - Vec3{x, y, z}) * (1.f / scale);
    float distance = maxDist / scale;
    if (!model->intersectRay(origin, inverse(dir), distance, false, ignoreM2)) return maxDist;
    return std::min(maxDist, distance * scale);
}

std::shared_ptr<const LocalCollisionTile> LocalMapCollision::tile(uint32_t mapId, uint32_t adtA, uint32_t adtB) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->tile(mapId, adtA, adtB);
}

size_t LocalMapCollision::residentTiles() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->tiles.size();
}
size_t LocalMapCollision::residentModels() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->models.size();
}

LocalStraightPath localStraightPath(float x1, float y1, float z1, float x2, float y2, float z2,
                                    const LocalPathGround& ground, const LocalPathBlocked& blocked, float step) {
    LocalStraightPath out;
    const float dx = x2 - x1, dy = y2 - y1, length = std::sqrt(dx * dx + dy * dy);
    const auto start = ground ? ground(x1, y1, z1 + kLocalWalkableClimb) : std::nullopt;
    if (!start || !std::isfinite(length) || !std::isfinite(z2)) {
        // PathGenerator on a map without a navigation mesh: the shortcut, as before.
        out.points = {{x1, y1, z1}, {x2, y2, z2}};
        return out;
    }
    out.points.push_back({x1, y1, *start});
    if (length < 1e-3f) { out.type = LocalPathType::Normal; return out; }
    if (!(step > 0.05f)) step = 1.f;
    const int samples = std::clamp(int(std::ceil(length / step)), 1, 1024);
    const float segment = length / float(samples);
    const float maxRise = std::max(kLocalWalkableClimb, segment * std::tan(kLocalWalkableSlopeDegrees * kPi / 180.f));
    LocalPathPoint previous = out.points.back();
    for (int i = 1; i <= samples; ++i) {
        const float t = float(i) / float(samples);
        const float x = x1 + dx * t, y = y1 + dy * t;
        const auto h = ground(x, y, previous.z + maxRise);
        // No ground (a hole, the edge of the data) or a rise / drop the agent cannot take between two samples.
        bool stop = !h || std::fabs(*h - previous.z) > maxRise;
        if (!stop && blocked) {
            const float lift = kLocalWalkableHeight * 0.5f;
            const auto wall = blocked(previous.x, previous.y, previous.z + lift, x, y, *h + lift);
            stop = wall && *wall;
        }
        if (stop) {
            out.type = out.points.size() > 1 ? LocalPathType::Incomplete : LocalPathType::NoPath;
            return out;
        }
        previous = {x, y, *h};
        out.points.push_back(previous);
    }
    out.type = LocalPathType::Normal;
    return out;
}

} // namespace wowee::game
