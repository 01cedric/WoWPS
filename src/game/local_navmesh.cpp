// P03 runtime navigation tiles and PathGenerator (see include/game/local_navmesh.hpp for the reference lines and
// the documented deviations).
#include "game/local_navmesh.hpp"

#include "DetourCommon.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "DetourNavMeshQuery.h"
#include "Recast.h"
#include "RecastAlloc.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <list>
#include <unordered_map>
#include <unordered_set>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace wowee::game {

namespace {

// NavTerrain (Collision/Maps/MapDefines.h:88-99).
constexpr unsigned char kNavGround = 0x01, kNavMagma = 0x02, kNavWater = 0x08;

// mmaps-config.yaml offmeshConnections at the pin: "map tileX,tileY (x y z) (x y z) radius" in server coordinates,
// both ways (TerrainBuilder::loadOffMeshConnections: dir 1, area and flags 0xFF). Blade's Edge Arena's two ropes.
struct OffMesh { uint32_t map; float a[3], b[3]; float radius; };
constexpr OffMesh kOffMesh[] = {
    {562, {6234.474121f, 256.563721f, 11.063726f}, {6230.162598f, 251.681976f, 11.199670f}, 2.1f},
    {562, {6242.273926f, 266.697540f, 11.090456f}, {6246.688965f, 272.064819f, 11.235604f}, 2.1f},
};
// mmaps-config.yaml meshSettings, in cells.
constexpr float kWalkableSlope = 60.f;
constexpr int kWalkableHeight = 6, kWalkableClimb = 6, kWalkableRadius = 2;
constexpr int kTileCells = 250;                         // 2000 / kLocalNavTilesPerGrid
constexpr int kBorderCells = kWalkableRadius + 3;       // MapBuilder.cpp:1075
constexpr int kMaxEdgeLen = 80 + 1;                     // vertexPerTileEdge + 1 (MapBuilder.cpp:1076)
constexpr float kMaxSimplificationError = 1.8f;
constexpr int kMinRegionArea = 60 * 60, kMergeRegionArea = 50 * 50;
constexpr float kOrigin = -32.f * kLocalNavGridSize;
constexpr int kTilesPerEdge = 64 * kLocalNavTilesPerGrid;
// Acore::IsValidMapCoord (MapDefines / GridDefines.h): |x|, |y| <= MAP_HALFSIZE - 0.5 and a finite z.
constexpr float kMapHalf = 32.f * kLocalNavGridSize - 0.5f;

bool validCoord(float x, float y, float z) {
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::fabs(x) <= kMapHalf && std::fabs(y) <= kMapHalf;
}

// The transient Recast memory of a build (rcAllocSetCustom), so the per-tile peak can be reported.
std::atomic<size_t> gRecastCurrent{0}, gRecastPeak{0};
void* recastAlloc(size_t size, rcAllocHint) {
    auto* block = static_cast<size_t*>(std::malloc(size + sizeof(size_t) * 2));
    if (!block) return nullptr;
    block[0] = size;
    const size_t now = gRecastCurrent += size;
    size_t peak = gRecastPeak.load();
    while (now > peak && !gRecastPeak.compare_exchange_weak(peak, now)) {}
    return block + 2;
}
void recastFree(void* ptr) {
    if (!ptr) return;
    auto* block = static_cast<size_t*>(ptr) - 2;
    gRecastCurrent -= block[0];
    std::free(block);
}

uint32_t tileKey(int tx, int ty) { return uint32_t(tx) << 16 | uint32_t(ty); }

// Detour's (y, z, x) order (PathGenerator: float point[] = { p.y, p.z, p.x }).
void toNav(float x, float y, float z, float* out) { out[0] = y; out[1] = z; out[2] = x; }
LocalPathPoint fromNav(const float* v) { return {v[2], v[0], v[1]}; }

float dist3Sqr(const LocalPathPoint& a, const LocalPathPoint& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

// PathGenerator::InRangeYZX / InRange.
bool inRangeYZX(const float* v1, const float* v2, float r, float h) {
    const float dx = v2[0] - v1[0], dy = v2[1] - v1[1], dz = v2[2] - v1[2];
    return (dx * dx + dz * dz) < r * r && std::fabs(dy) < h;
}
bool inRange(const LocalPathPoint& p1, const LocalPathPoint& p2, float r, float h) {
    const float dx = p1.x - p2.x, dy = p1.y - p2.y;
    return (dx * dx + dy * dy) < r * r && std::fabs(p1.z - p2.z) < h;
}

struct MapMesh {
    dtNavMesh* mesh = nullptr;
    dtNavMeshQuery* query = nullptr;
    std::unordered_map<uint32_t, dtTileRef> tiles;     // built tiles with polygons
    std::list<uint32_t> lru;                           // most recent first
    std::unordered_map<uint32_t, std::list<uint32_t>::iterator> lruAt;
    std::unordered_map<uint32_t, size_t> tileBytes;
    std::unordered_set<uint32_t> empty, unknown, queued;
    ~MapMesh() {
        if (query) dtFreeNavMeshQuery(query);
        if (mesh) dtFreeNavMesh(mesh);
    }
};

} // namespace

struct LocalNavMesh::Impl {
    LocalNavGeometry geometry;
    size_t maxTiles = 48;
    std::function<std::optional<float>(uint32_t, float, float, float)> ground;
    std::unordered_map<uint32_t, std::unique_ptr<MapMesh>> maps;
    std::deque<std::pair<uint32_t, uint32_t>> queue;   // (map, tile key)
    LocalNavMeshStats stats;

    MapMesh* map(uint32_t mapId) {
        auto& slot = maps[mapId];
        if (slot) return slot.get();
        auto created = std::make_unique<MapMesh>();
        created->mesh = dtAllocNavMesh();
        dtNavMeshParams params{};
        params.orig[0] = kOrigin; params.orig[1] = 0.f; params.orig[2] = kOrigin;
        params.tileWidth = kLocalNavTileSize; params.tileHeight = kLocalNavTileSize;
        params.maxTiles = int(maxTiles + 16);
        params.maxPolys = 1 << 15;
        if (!created->mesh || dtStatusFailed(created->mesh->init(&params))) return nullptr;
        created->query = dtAllocNavMeshQuery();
        // MMapMgr::GetNavMeshQuery: query->init(navMesh, 1024).
        if (!created->query || dtStatusFailed(created->query->init(created->mesh, 1024))) return nullptr;
        slot = std::move(created);
        return slot.get();
    }

    static void tileOf(float x, float y, int& tx, int& ty) {
        tx = int(std::floor((y - kOrigin) / kLocalNavTileSize));
        ty = int(std::floor((x - kOrigin) / kLocalNavTileSize));
    }

    void touch(MapMesh& m, uint32_t key) {
        if (auto it = m.lruAt.find(key); it != m.lruAt.end()) m.lru.erase(it->second);
        m.lru.push_front(key);
        m.lruAt[key] = m.lru.begin();
    }

    void enqueue(uint32_t mapId, MapMesh& m, uint32_t key) {
        if (m.tiles.count(key) || m.empty.count(key) || m.unknown.count(key) || m.queued.count(key)) return;
        m.queued.insert(key);
        queue.emplace_back(mapId, key);
    }

    bool built(MapMesh& m, int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= kTilesPerEdge || ty >= kTilesPerEdge) return false;
        return m.mesh->getTileAt(tx, ty, 0) != nullptr;
    }

    void evict(MapMesh& m) {
        while (m.tiles.size() > maxTiles && !m.lru.empty()) {
            const uint32_t key = m.lru.back();
            m.lru.pop_back();
            m.lruAt.erase(key);
            if (auto it = m.tiles.find(key); it != m.tiles.end()) {
                m.mesh->removeTile(it->second, nullptr, nullptr);  // DT_TILE_FREE_DATA frees the data
                m.tiles.erase(it);
                m.tileBytes.erase(key);
            }
        }
    }

    // One tile's work: gathered on the calling thread, rasterized by Recast (here or on the worker), added on the calling
    // thread (dtNavMesh is not shared across threads).
    struct Job {
        uint32_t mapId = 0, key = 0;
        float minX = 0, minY = 0;
        std::vector<float> verts;  // Detour order
        std::vector<int> tris;
        std::vector<int> liquidTris;            // 4.1899
        std::vector<unsigned char> liquidAreas;
        std::vector<float> offMeshVerts, offMeshRads;  // Detour order, two points per connection
        std::vector<unsigned char> offMeshDirs, offMeshAreas;
        std::vector<unsigned short> offMeshFlags;
        float lowZ = 0, highZ = 0;
        bool ok = false;
        bool noData = false;  // the geometry callback knew nothing there
        unsigned char* navData = nullptr;
        int navSize = 0;
        double ms = 0;
        size_t transient = 0;
    };

    // The geometry of a tile (the calling thread); false when the data does not know it.
    bool gather(uint32_t mapId, uint32_t key, Job& job) {
        const int tx = int(key >> 16), ty = int(key & 0xFFFF);
        job.mapId = mapId; job.key = key;
        job.minY = kOrigin + float(tx) * kLocalNavTileSize;
        job.minX = kOrigin + float(ty) * kLocalNavTileSize;
        const float pad = float(kBorderCells) * kLocalNavCellSize + 1.f;
        LocalNavBounds box{job.minX - pad, job.minY - pad, job.minX + kLocalNavTileSize + pad, job.minY + kLocalNavTileSize + pad};
        LocalNavGeometryData geo;
        if (!geometry || !geometry(mapId, box, geo) || (geo.tris.empty() && geo.liquidTris.empty()) || geo.verts.size() < 9) return false;
        const int nv = int(geo.verts.size() / 3);
        job.verts.resize(geo.verts.size());
        job.lowZ = FLT_MAX; job.highZ = -FLT_MAX;
        for (int i = 0; i < nv; ++i) {
            toNav(geo.verts[i * 3], geo.verts[i * 3 + 1], geo.verts[i * 3 + 2], &job.verts[i * 3]);
            job.lowZ = std::min(job.lowZ, geo.verts[i * 3 + 2]);
            job.highZ = std::max(job.highZ, geo.verts[i * 3 + 2]);
        }
        job.tris = std::move(geo.tris);
        job.liquidTris = std::move(geo.liquidTris);
        job.liquidAreas = std::move(geo.liquidAreas);
        job.liquidAreas.resize(job.liquidTris.size() / 3, kNavWater);
        // The off-mesh connections that start in this tile.
        for (const auto& c : kOffMesh) {
            if (c.map != mapId || c.a[0] < job.minX || c.a[0] >= job.minX + kLocalNavTileSize ||
                c.a[1] < job.minY || c.a[1] >= job.minY + kLocalNavTileSize) continue;
            float a[3], b[3];
            toNav(c.a[0], c.a[1], c.a[2], a);
            toNav(c.b[0], c.b[1], c.b[2], b);
            job.offMeshVerts.insert(job.offMeshVerts.end(), {a[0], a[1], a[2], b[0], b[1], b[2]});
            job.offMeshRads.push_back(c.radius);
            job.offMeshDirs.push_back(1);
            job.offMeshAreas.push_back(0xFF);
            job.offMeshFlags.push_back(0xFF);
        }
        return true;
    }

    // TileBuilder::buildMoveMapTile for one runtime tile (any thread: touches only the job).
    static void rasterize(Job& job) {
        const auto started = std::chrono::steady_clock::now();
        const int tx = int(job.key >> 16), ty = int(job.key & 0xFFFF);
        const int nv = int(job.verts.size() / 3), nt = int(job.tris.size() / 3);
        rcAllocSetCustom(recastAlloc, recastFree);
        gRecastPeak = gRecastCurrent.load();
        const size_t baseline = gRecastCurrent.load();
        rcContext ctx(false);
        rcConfig cfg{};
        cfg.cs = kLocalNavCellSize; cfg.ch = kLocalNavCellSize;
        cfg.walkableSlopeAngle = kWalkableSlope;
        cfg.walkableHeight = kWalkableHeight; cfg.walkableClimb = kWalkableClimb; cfg.walkableRadius = kWalkableRadius;
        cfg.tileSize = kTileCells; cfg.borderSize = kBorderCells;
        cfg.maxEdgeLen = kMaxEdgeLen; cfg.maxSimplificationError = kMaxSimplificationError;
        cfg.minRegionArea = kMinRegionArea; cfg.mergeRegionArea = kMergeRegionArea;
        cfg.maxVertsPerPoly = DT_VERTS_PER_POLYGON;
        cfg.detailSampleDist = cfg.cs * 16; cfg.detailSampleMaxError = cfg.ch * 1;
        cfg.width = cfg.height = kTileCells + kBorderCells * 2;
        cfg.bmin[0] = job.minY - float(kBorderCells) * cfg.cs; cfg.bmin[2] = job.minX - float(kBorderCells) * cfg.cs;
        cfg.bmax[0] = job.minY + kLocalNavTileSize + float(kBorderCells) * cfg.cs;
        cfg.bmax[2] = job.minX + kLocalNavTileSize + float(kBorderCells) * cfg.cs;
        cfg.bmin[1] = job.lowZ - 1.f; cfg.bmax[1] = job.highZ + 1.f;

        rcHeightfield* solid = rcAllocHeightfield();
        rcCompactHeightfield* chf = nullptr;
        rcContourSet* cset = nullptr;
        rcPolyMesh* pmesh = nullptr;
        rcPolyMeshDetail* dmesh = nullptr;
        do {
            if (!solid || !rcCreateHeightfield(&ctx, *solid, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch)) break;
            std::vector<unsigned char> triFlags(size_t(nt), kNavGround);
            rcClearUnwalkableTriangles(&ctx, cfg.walkableSlopeAngle, job.verts.data(), nv, job.tris.data(), nt, triFlags.data());
            if (nt && !rcRasterizeTriangles(&ctx, job.verts.data(), nv, job.tris.data(), triFlags.data(), nt, *solid, cfg.walkableClimb)) break;
            rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *solid);
            rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *solid);
            rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *solid);
            // the liquid surfaces after the filters, with their own areas (MapBuilder.cpp:668-669).
            if (const int lt = int(job.liquidTris.size() / 3);
                lt && !rcRasterizeTriangles(&ctx, job.verts.data(), nv, job.liquidTris.data(), job.liquidAreas.data(), lt, *solid, cfg.walkableClimb)) break;
            chf = rcAllocCompactHeightfield();
            if (!chf || !rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *solid, *chf)) break;
            rcFreeHeightField(solid); solid = nullptr;
            if (!rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf)) break;
            if (!rcBuildDistanceField(&ctx, *chf)) break;
            if (!rcBuildRegions(&ctx, *chf, cfg.borderSize, cfg.minRegionArea, cfg.mergeRegionArea)) break;
            cset = rcAllocContourSet();
            if (!cset || !rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset)) break;
            pmesh = rcAllocPolyMesh();
            if (!pmesh || !rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh)) break;
            dmesh = rcAllocPolyMeshDetail();
            if (!dmesh || !rcBuildPolyMeshDetail(&ctx, *pmesh, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError, *dmesh)) break;
            if (pmesh->npolys == 0) { job.ok = true; break; }
            // MapBuilder.cpp:763-765: walkable polygons take their area as flags.
            for (int i = 0; i < pmesh->npolys; ++i)
                if (pmesh->areas[i] & RC_WALKABLE_AREA) pmesh->flags[i] = pmesh->areas[i];
            dtNavMeshCreateParams params{};
            params.verts = pmesh->verts; params.vertCount = pmesh->nverts;
            params.polys = pmesh->polys; params.polyAreas = pmesh->areas; params.polyFlags = pmesh->flags;
            params.polyCount = pmesh->npolys; params.nvp = pmesh->nvp;
            params.detailMeshes = dmesh->meshes; params.detailVerts = dmesh->verts; params.detailVertsCount = dmesh->nverts;
            params.detailTris = dmesh->tris; params.detailTriCount = dmesh->ntris;
            params.offMeshConVerts = job.offMeshVerts.empty() ? nullptr : job.offMeshVerts.data();
            params.offMeshConRad = job.offMeshRads.empty() ? nullptr : job.offMeshRads.data();
            params.offMeshConDir = job.offMeshDirs.empty() ? nullptr : job.offMeshDirs.data();
            params.offMeshConAreas = job.offMeshAreas.empty() ? nullptr : job.offMeshAreas.data();
            params.offMeshConFlags = job.offMeshFlags.empty() ? nullptr : job.offMeshFlags.data();
            params.offMeshConCount = int(job.offMeshRads.size());
            params.walkableHeight = kLocalNavCellSize * float(kWalkableHeight);
            params.walkableRadius = kLocalNavCellSize * float(kWalkableRadius);
            params.walkableClimb = kLocalNavCellSize * float(kWalkableClimb);
            params.tileX = tx; params.tileY = ty; params.tileLayer = 0;
            params.bmin[0] = job.minY; params.bmin[1] = pmesh->bmin[1]; params.bmin[2] = job.minX;
            params.bmax[0] = job.minY + kLocalNavTileSize; params.bmax[1] = pmesh->bmax[1]; params.bmax[2] = job.minX + kLocalNavTileSize;
            params.cs = cfg.cs; params.ch = cfg.ch;
            params.buildBvTree = true;
            if (!dtCreateNavMeshData(&params, &job.navData, &job.navSize)) break;
            job.ok = true;
        } while (false);
        job.transient = gRecastPeak.load() - baseline;
        rcFreeHeightField(solid);
        rcFreeCompactHeightfield(chf);
        rcFreeContourSet(cset);
        rcFreePolyMesh(pmesh);
        rcFreePolyMeshDetail(dmesh);
        job.verts.clear(); job.verts.shrink_to_fit();
        job.tris.clear(); job.tris.shrink_to_fit();
        job.liquidTris.clear(); job.liquidTris.shrink_to_fit();
        job.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    }

    // Adds a finished tile (the calling thread).
    void finish(Job& job) {
        stats.lastBuildMs = job.ms;
        stats.maxBuildMs = std::max(stats.maxBuildMs, job.ms);
        stats.totalBuildMs += job.ms;
        stats.maxTransientBytes = std::max(stats.maxTransientBytes, job.transient);
        ++stats.builtTotal;
        auto* m = map(job.mapId);
        if (!m) { if (job.navData) dtFree(job.navData); job.navData = nullptr; return; }
        m->queued.erase(job.key);
        if (job.noData || !job.ok) { m->unknown.insert(job.key); return; }
        if (!job.navData) { m->empty.insert(job.key); return; }
        dtTileRef ref = 0;
        if (dtStatusFailed(m->mesh->addTile(job.navData, job.navSize, DT_TILE_FREE_DATA, 0, &ref))) {
            dtFree(job.navData);
            job.navData = nullptr;
            m->unknown.insert(job.key);
            return;
        }
        job.navData = nullptr;
        m->tiles[job.key] = ref;
        m->tileBytes[job.key] = size_t(job.navSize);
        stats.maxTileBytes = std::max(stats.maxTileBytes, size_t(job.navSize));
        touch(*m, job.key);
        evict(*m);
    }

    bool build(uint32_t mapId, MapMesh& m, uint32_t key) {
        if (m.tiles.count(key) || m.empty.count(key) || m.unknown.count(key)) { m.queued.erase(key); return true; }
        Job job;
        if (!gather(mapId, key, job)) { m.queued.erase(key); m.unknown.insert(key); return false; }
        rasterize(job);
        const bool ok = job.ok;
        finish(job);
        return ok;
    }

    // The worker (asynchronous mode): one job in flight.
    bool async = false;
    std::thread worker;
    std::mutex jobMutex;
    std::condition_variable jobReady;
    std::unique_ptr<Job> inFlight, done;
    bool stopping = false;
    void workerLoop() {
        std::unique_lock<std::mutex> lock(jobMutex);
        while (true) {
            jobReady.wait(lock, [&] { return stopping || (inFlight && !done); });
            if (stopping) return;
            Job* job = inFlight.get();  // stays in inFlight while it runs, so pump() sees the worker busy
            lock.unlock();
            // the geometry is gathered here too, so a first load of an ADT's files never runs on the frame.
            if (gather(job->mapId, job->key, *job)) rasterize(*job);
            else job->noData = true;
            lock.lock();
            done = std::move(inFlight);
        }
    }

    // ---------------------------------------------------------------------------------- PathGenerator
    struct Gen {
        Impl& owner;
        uint32_t mapId;
        MapMesh& m;
        LocalNavPathOptions options;
        dtQueryFilter filter;
        LocalPathPoint start, end, actualEnd;
        uint32_t type = kLocalPathBlank;
        std::vector<LocalPathPoint> points;
        dtPolyRef polys[kLocalNavMaxPathLength];
        uint32_t polyLength = 0;
        uint32_t pointLimit = kLocalNavMaxPointPathLength;

        void normalize() {
            if (!owner.ground) return;
            for (auto& p : points) if (const auto z = owner.ground(mapId, p.x, p.y, p.z)) p.z = *z;
        }
        void shortcut() {
            polyLength = 0;
            points = {start, actualEnd};
            normalize();
            type = kLocalPathShortcut;
        }
        void farFlags(bool s, bool e) {
            if (s) type |= kLocalPathFarFromPolyStart;
            if (e) type |= kLocalPathFarFromPolyEnd;
        }
        dtPolyRef polyByLocation(const float* point, float* distance) const {
            float extents[3] = {3.f, 5.f, 3.f};
            float closest[3] = {0, 0, 0};
            dtPolyRef ref = 0;
            if (dtStatusSucceed(m.query->findNearestPoly(point, extents, &filter, &ref, closest)) && ref) {
                *distance = dtVdist(closest, point);
                return ref;
            }
            extents[1] = 50.f;
            if (dtStatusSucceed(m.query->findNearestPoly(point, extents, &filter, &ref, closest)) && ref) {
                *distance = dtVdist(closest, point);
                return ref;
            }
            *distance = FLT_MAX;
            return 0;
        }

        static uint32_t fixupCorridor(dtPolyRef* path, uint32_t npath, uint32_t maxPath, const dtPolyRef* visited, uint32_t nvisited) {
            int32_t furthestPath = -1, furthestVisited = -1;
            for (int32_t i = int32_t(npath) - 1; i >= 0; --i) {
                bool found = false;
                for (int32_t j = int32_t(nvisited) - 1; j >= 0; --j)
                    if (path[i] == visited[j]) { furthestPath = i; furthestVisited = j; found = true; }
                if (found) break;
            }
            if (furthestPath == -1 || furthestVisited == -1) return npath;
            const uint32_t req = nvisited - uint32_t(furthestVisited);
            const uint32_t orig = uint32_t(furthestPath + 1) < npath ? uint32_t(furthestPath + 1) : npath;
            uint32_t size = npath > orig ? npath - orig : 0;
            if (req + size > maxPath) size = maxPath - req;
            if (size) std::memmove(path + req, path + orig, size * sizeof(dtPolyRef));
            for (uint32_t i = 0; i < req; ++i) path[i] = visited[(nvisited - 1) - i];
            return req + size;
        }

        bool steerTarget(const float* startPos, const float* endPos, float minTargetDist, const dtPolyRef* path,
                         uint32_t pathSize, float* steerPos, unsigned char& steerFlag, dtPolyRef& steerRef) {
            constexpr int kMaxSteer = 3;
            float steerPath[kMaxSteer * 3];
            unsigned char steerFlags[kMaxSteer];
            dtPolyRef steerPolys[kMaxSteer];
            int nsteer = 0;
            if (dtStatusFailed(m.query->findStraightPath(startPos, endPos, path, int(pathSize), steerPath, steerFlags,
                                                         steerPolys, &nsteer, kMaxSteer)) || !nsteer)
                return false;
            int ns = 0;
            while (ns < nsteer) {
                if ((steerFlags[ns] & DT_STRAIGHTPATH_OFFMESH_CONNECTION) ||
                    !inRangeYZX(&steerPath[ns * 3], startPos, minTargetDist, 1000.f))
                    break;
                ++ns;
            }
            if (ns >= nsteer) return false;
            dtVcopy(steerPos, &steerPath[ns * 3]);
            steerPos[1] = startPos[1];
            steerFlag = steerFlags[ns];
            steerRef = steerPolys[ns];
            return true;
        }

        dtStatus smoothPath(const float* startPos, const float* endPos, float* smooth, int* smoothSize, uint32_t maxSize) {
            *smoothSize = 0;
            uint32_t nsmooth = 0;
            dtPolyRef corridor[kLocalNavMaxPathLength];
            std::memcpy(corridor, polys, sizeof(dtPolyRef) * polyLength);
            uint32_t ncorridor = polyLength;
            float iterPos[3], targetPos[3];
            if (polyLength > 1) {
                if (dtStatusFailed(m.query->closestPointOnPolyBoundary(corridor[0], startPos, iterPos))) return DT_FAILURE;
                if (dtStatusFailed(m.query->closestPointOnPolyBoundary(corridor[ncorridor - 1], endPos, targetPos))) return DT_FAILURE;
            } else {
                dtVcopy(iterPos, startPos);
                dtVcopy(targetPos, endPos);
            }
            dtVcopy(&smooth[nsmooth * 3], iterPos);
            ++nsmooth;
            while (ncorridor && nsmooth < maxSize) {
                float steerPos[3];
                unsigned char steerFlag = 0;
                dtPolyRef steerRef = 0;
                if (!steerTarget(iterPos, targetPos, kLocalNavSmoothSlop, corridor, ncorridor, steerPos, steerFlag, steerRef)) break;
                const bool endOfPath = (steerFlag & DT_STRAIGHTPATH_END) != 0;
                const bool offMesh = (steerFlag & DT_STRAIGHTPATH_OFFMESH_CONNECTION) != 0;
                float delta[3];
                dtVsub(delta, steerPos, iterPos);
                float len = std::sqrt(dtVdot(delta, delta));
                if ((endOfPath || offMesh) && len < kLocalNavSmoothStep) len = 1.f;
                else len = kLocalNavSmoothStep / len;
                float moveTgt[3];
                dtVmad(moveTgt, iterPos, delta, len);
                float result[3];
                constexpr int kMaxVisit = 16;
                dtPolyRef visited[kMaxVisit];
                int nvisited = 0;
                if (dtStatusFailed(m.query->moveAlongSurface(corridor[0], iterPos, moveTgt, &filter, result, visited, &nvisited, kMaxVisit)))
                    return DT_FAILURE;
                ncorridor = fixupCorridor(corridor, ncorridor, kLocalNavMaxPathLength, visited, uint32_t(nvisited));
                m.query->getPolyHeight(corridor[0], result, &result[1]);
                result[1] += 0.5f;
                dtVcopy(iterPos, result);
                if (endOfPath && inRangeYZX(iterPos, steerPos, kLocalNavSmoothSlop, 1.f)) {
                    dtVcopy(iterPos, targetPos);
                    if (nsmooth < maxSize) { dtVcopy(&smooth[nsmooth * 3], iterPos); ++nsmooth; }
                    break;
                } else if (offMesh && inRangeYZX(iterPos, steerPos, kLocalNavSmoothSlop, 1.f)) {
                    // advance up to and over the off-mesh connection.
                    dtPolyRef prevRef = 0, polyRef = corridor[0];
                    uint32_t npos = 0;
                    while (npos < ncorridor && polyRef != steerRef) { prevRef = polyRef; polyRef = corridor[npos]; ++npos; }
                    for (uint32_t i = npos; i < ncorridor; ++i) corridor[i - npos] = corridor[i];
                    ncorridor -= npos;
                    float connStart[3], connEnd[3];
                    if (dtStatusSucceed(m.mesh->getOffMeshConnectionPolyEndPoints(prevRef, polyRef, connStart, connEnd))) {
                        if (nsmooth < maxSize) { dtVcopy(&smooth[nsmooth * 3], connStart); ++nsmooth; }
                        dtVcopy(iterPos, connEnd);
                        if (dtStatusFailed(m.query->getPolyHeight(corridor[0], iterPos, &iterPos[1]))) return DT_FAILURE;
                        iterPos[1] += 0.5f;
                    }
                }
                if (nsmooth < maxSize) { dtVcopy(&smooth[nsmooth * 3], iterPos); ++nsmooth; }
            }
            *smoothSize = int(nsmooth);
            return nsmooth < kLocalNavMaxPointPathLength ? DT_SUCCESS : DT_FAILURE;
        }

        void pointPath(const float* startPoint, const float* endPoint) {
            float path[kLocalNavMaxPointPathLength * 3];
            int count = 0;
            dtStatus result = DT_FAILURE;
            if (options.straightPath)
                result = m.query->findStraightPath(startPoint, endPoint, polys, int(polyLength), path, nullptr, nullptr, &count, int(pointLimit));
            else
                result = smoothPath(startPoint, endPoint, path, &count, pointLimit);
            if (polyLength == 1 && count == 1 && !(result & DT_SLOPE_TOO_STEEP)) {
                dtVcopy(&path[3], endPoint);
                ++count;
            } else if (count < 2 || dtStatusFailed(result)) {
                shortcut();
                type |= kLocalPathNoPath;
                return;
            } else if (uint32_t(count) >= pointLimit) {
                shortcut();
                type |= kLocalPathShort;
                return;
            }
            points.resize(size_t(count));
            for (int i = 0; i < count; ++i) points[size_t(i)] = fromNav(&path[i * 3]);
            normalize();
            actualEnd = points.back();
            if (options.forceDestination && (!(type & kLocalPathNormal) || !inRange(end, actualEnd, 1.f, 1.f))) {
                if (dist3Sqr(actualEnd, end) < 0.3f * dist3Sqr(start, end)) {
                    actualEnd = end;
                    points.back() = end;
                } else {
                    actualEnd = end;
                    shortcut();
                }
                type = kLocalPathNormal | kLocalPathNotUsingPath;
            }
        }

        void polyPath() {
            float startPoint[3], endPoint[3];
            toNav(start.x, start.y, start.z, startPoint);
            toNav(end.x, end.y, end.z, endPoint);
            float distStart = FLT_MAX, distEnd = FLT_MAX;
            const dtPolyRef startPoly = polyByLocation(startPoint, &distStart);
            const dtPolyRef endPoly = polyByLocation(endPoint, &distEnd);
            type = kLocalPathNormal;
            if (!startPoly || !endPoly) {
                shortcut();
                if (options.canFly) { type = kLocalPathNormal | kLocalPathNotUsingPath; return; }
                type = kLocalPathNoPath;
                return;
            }
            const bool startFar = distStart > 7.f, endFar = distEnd > 7.f;
            if (startFar || endFar) {
                if (options.canFly) {
                    shortcut();
                    type = kLocalPathNormal | kLocalPathNotUsingPath;
                    farFlags(startFar, endFar);
                    return;
                }
                float closest[3];
                if (dtStatusSucceed(m.query->closestPointOnPoly(endPoly, endPoint, closest, nullptr))) {
                    dtVcopy(endPoint, closest);
                    actualEnd = fromNav(endPoint);
                }
                type = kLocalPathIncomplete;
                farFlags(startFar, endFar);
            }
            if (startPoly == endPoly) {
                polys[0] = startPoly;
                polyLength = 1;
                if (startFar || endFar) { type = kLocalPathIncomplete; farFlags(startFar, endFar); }
                else type = kLocalPathNormal;
                pointPath(startPoint, endPoint);
                return;
            }
            int count = 0;
            const dtStatus status = m.query->findPath(startPoly, endPoly, startPoint, endPoint, &filter, polys, &count,
                                                      int(kLocalNavMaxPathLength));
            polyLength = uint32_t(count);
            if (!polyLength || dtStatusFailed(status)) {
                shortcut();
                type = kLocalPathNoPath;
                return;
            }
            if (polys[polyLength - 1] == endPoly && !(type & kLocalPathIncomplete)) type = kLocalPathNormal;
            else type = kLocalPathIncomplete;
            farFlags(startFar, endFar);
            pointPath(startPoint, endPoint);
        }
    };
};

LocalNavMesh::LocalNavMesh(LocalNavGeometry geometry, size_t maxTiles, bool asyncBuild) : impl_(std::make_unique<Impl>()) {
    impl_->geometry = std::move(geometry);
    impl_->maxTiles = std::max<size_t>(maxTiles, 4);
    impl_->async = asyncBuild;
    if (asyncBuild) impl_->worker = std::thread([impl = impl_.get()] { impl->workerLoop(); });
}
LocalNavMesh::~LocalNavMesh() {
    if (impl_->worker.joinable()) {
        { std::lock_guard<std::mutex> lock(impl_->jobMutex); impl_->stopping = true; }
        impl_->jobReady.notify_all();
        impl_->worker.join();
    }
    for (auto* j : {impl_->inFlight.get(), impl_->done.get()}) if (j && j->navData) dtFree(j->navData);
}

void LocalNavMesh::setGround(std::function<std::optional<float>(uint32_t, float, float, float)> ground) {
    impl_->ground = std::move(ground);
}

bool LocalNavMesh::haveTile(uint32_t mapId, float x, float y) {
    auto* m = impl_->map(mapId);
    if (!m) return false;
    int tx, ty;
    Impl::tileOf(x, y, tx, ty);
    if (tx < 0 || ty < 0 || tx >= kTilesPerEdge || ty >= kTilesPerEdge) return false;
    const uint32_t key = tileKey(tx, ty);
    if (impl_->built(*m, tx, ty)) { impl_->touch(*m, key); return true; }
    impl_->enqueue(mapId, *m, key);
    return false;
}

void LocalNavMesh::requestTiles(uint32_t mapId, float minX, float minY, float maxX, float maxY) {
    auto* m = impl_->map(mapId);
    if (!m) return;
    int tx0, ty0, tx1, ty1;
    Impl::tileOf(minX, minY, tx0, ty0);
    Impl::tileOf(maxX, maxY, tx1, ty1);
    for (int tx = std::max(0, tx0); tx <= std::min(kTilesPerEdge - 1, tx1); ++tx)
        for (int ty = std::max(0, ty0); ty <= std::min(kTilesPerEdge - 1, ty1); ++ty)
            impl_->enqueue(mapId, *m, tileKey(tx, ty));
}

size_t LocalNavMesh::pump(double budgetMs) {
    const auto started = std::chrono::steady_clock::now();
    const auto elapsed = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count(); };
    size_t built = 0;
    if (impl_->async) {
        // Take a finished tile, then hand the next one to the worker; neither the geometry nor the rasterization runs on
        // this thread.
        std::unique_ptr<Impl::Job> finished;
        bool busy = false;
        {
            std::lock_guard<std::mutex> lock(impl_->jobMutex);
            finished = std::move(impl_->done);
            busy = impl_->inFlight != nullptr;
        }
        if (finished) { impl_->finish(*finished); ++built; }
        while (!busy && !impl_->queue.empty() && elapsed() < budgetMs) {
            const auto [mapId, key] = impl_->queue.front();
            impl_->queue.pop_front();
            auto* m = impl_->map(mapId);
            if (!m) continue;
            if (m->tiles.count(key) || m->empty.count(key) || m->unknown.count(key)) { m->queued.erase(key); continue; }
            auto job = std::make_unique<Impl::Job>();
            job->mapId = mapId;
            job->key = key;
            {
                std::lock_guard<std::mutex> lock(impl_->jobMutex);
                impl_->inFlight = std::move(job);
            }
            impl_->jobReady.notify_one();
            busy = true;
        }
        return built;
    }
    while (!impl_->queue.empty()) {
        const auto [mapId, key] = impl_->queue.front();
        impl_->queue.pop_front();
        if (auto* m = impl_->map(mapId)) { impl_->build(mapId, *m, key); ++built; }
        if (elapsed() >= budgetMs) break;
    }
    return built;
}

bool LocalNavMesh::buildTileAt(uint32_t mapId, float x, float y) {
    auto* m = impl_->map(mapId);
    if (!m) return false;
    int tx, ty;
    Impl::tileOf(x, y, tx, ty);
    if (tx < 0 || ty < 0 || tx >= kTilesPerEdge || ty >= kTilesPerEdge) return false;
    const uint32_t key = tileKey(tx, ty);
    impl_->build(mapId, *m, key);
    return impl_->built(*m, tx, ty);
}

LocalNavPath LocalNavMesh::calculatePath(uint32_t mapId, float x, float y, float z, float destX, float destY, float destZ,
                                         const LocalNavPathOptions& options) {
    LocalNavPath out;
    if (!validCoord(destX, destY, destZ) || !validCoord(x, y, z)) return out;  // CalculatePath returns false
    auto* m = impl_->map(mapId);
    if (!m) {
        out.type = kLocalPathNormal | kLocalPathNotUsingPath;
        out.points = {{x, y, z}, {destX, destY, destZ}};
        out.actualEnd = out.points.back();
        return out;
    }
    Impl::Gen gen{*impl_, mapId, *m};
    gen.options = options;
    gen.start = {x, y, z};
    gen.end = gen.actualEnd = {destX, destY, destZ};
    if (options.pathLengthLimit > 0)
        gen.pointLimit = std::min<uint32_t>(uint32_t(options.pathLengthLimit / kLocalNavSmoothStep), kLocalNavMaxPointPathLength);
    // HaveTile(start) && HaveTile(dest); the tiles between are queued too (the reference holds the whole grid).
    bool have = true;
    {
        int tx0, ty0, tx1, ty1;
        Impl::tileOf(std::min(x, destX), std::min(y, destY), tx0, ty0);
        Impl::tileOf(std::max(x, destX), std::max(y, destY), tx1, ty1);
        if ((tx1 - tx0 + 1) * (ty1 - ty0 + 1) <= 36) requestTiles(mapId, std::min(x, destX), std::min(y, destY), std::max(x, destX), std::max(y, destY));
        have = haveTile(mapId, x, y) & haveTile(mapId, destX, destY);
    }
    if (!have) {
        gen.shortcut();
        out.type = kLocalPathNormal | kLocalPathNotUsingPath;
        out.points = std::move(gen.points);
        out.actualEnd = gen.actualEnd;
        return out;
    }
    // CreateFilter: NAV_GROUND for a creature that can walk, NAV_WATER | NAV_MAGMA for one that can enter water (a
    // player both); the off-mesh links carry 0xFF.
    gen.filter.setIncludeFlags(uint16_t((options.canWalk ? kNavGround : 0) | (options.canEnterWater ? (kNavWater | kNavMagma) : 0) |
                                        options.sourceTerrain));  // UpdateFilter
    gen.filter.setExcludeFlags(0);
    gen.polyPath();
    out.type = gen.type;
    out.points = std::move(gen.points);
    out.actualEnd = gen.actualEnd;
    return out;
}

LocalNavMeshStats LocalNavMesh::stats() const {
    LocalNavMeshStats s = impl_->stats;
    s.residentTiles = s.residentBytes = s.emptyTiles = s.unknownTiles = 0;
    for (const auto& [id, m] : impl_->maps) {
        s.residentTiles += m->tiles.size();
        for (const auto& [k, b] : m->tileBytes) s.residentBytes += b;
        s.emptyTiles += m->empty.size();
        s.unknownTiles += m->unknown.size();
    }
    s.pendingTiles = impl_->queue.size();
    return s;
}

} // namespace wowee::game
