// 4.1899 P03 runtime navigation tiles and PathGenerator (include/game/local_navmesh.hpp) on synthetic geometry authored
// here - a wall with a gap, a raised platform reached by a ramp, a closed enclosure, no data at all. No Blizzard data.
#include "game/local_navmesh.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include <chrono>
#include <thread>
#include <algorithm>

using namespace wowee::game;

namespace {

struct Mesh {
    std::vector<float> v;
    std::vector<int> t;
    int vert(float x, float y, float z) { v.insert(v.end(), {x, y, z}); return int(v.size() / 3 - 1); }
    void quad(int a, int b, int c, int d) { t.insert(t.end(), {a, b, c, a, c, d}); }
    // A horizontal rectangle at z, split into cells so long edges stay small.
    void floor(float x0, float y0, float x1, float y1, float z, float cell = 10.f) {
        const int nx = std::max(1, int(std::ceil((x1 - x0) / cell))), ny = std::max(1, int(std::ceil((y1 - y0) / cell)));
        std::vector<int> ids;
        for (int j = 0; j <= ny; ++j)
            for (int i = 0; i <= nx; ++i) ids.push_back(vert(x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny, z));
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                const int a = ids[j * (nx + 1) + i], b = a + 1, c = ids[(j + 1) * (nx + 1) + i + 1], d = c - 1;
                quad(a, b, c, d);
            }
    }
    // A closed box (top and four sides).
    void box(float x0, float y0, float z0, float x1, float y1, float z1) {
        const int a = vert(x0, y0, z0), b = vert(x1, y0, z0), c = vert(x1, y1, z0), d = vert(x0, y1, z0);
        const int e = vert(x0, y0, z1), f = vert(x1, y0, z1), g = vert(x1, y1, z1), h = vert(x0, y1, z1);
        quad(e, f, g, h);
        quad(a, b, f, e); quad(b, c, g, f); quad(c, d, h, g); quad(d, a, e, h);
    }
    LocalNavGeometry provider562() const {
        return [this](uint32_t mapId, const LocalNavBounds&, LocalNavGeometryData& out) {
            if (mapId != 562) return false;
            out.verts = v; out.tris = t;
            return true;
        };
    }
    LocalNavGeometry provider(bool* asked = nullptr) const {
        return [this, asked](uint32_t mapId, const LocalNavBounds&, LocalNavGeometryData& out) {
            if (asked) *asked = true;
            if (mapId != 1) return false;
            out.verts = v;
            out.tris = t;
            return true;
        };
    }
};

bool segmentCrossesWall(const LocalPathPoint& a, const LocalPathPoint& b, float wallX0, float wallX1, float gapY0, float gapY1) {
    // Any sample of the segment inside the wall's x band outside the gap.
    for (int s = 0; s <= 50; ++s) {
        const float t = float(s) / 50.f;
        const float x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t;
        if (x > wallX0 && x < wallX1 && (y < gapY0 || y > gapY1)) return true;
    }
    return false;
}

void buildAll(LocalNavMesh& nav, uint32_t map, float x0, float y0, float x1, float y1) {
    nav.requestTiles(map, x0, y0, x1, y1);
    while (nav.pump(1000.0)) {}
}

} // namespace

int main() {
    // 1) No client data: the shortcut, PATHFIND_NOT_USING_PATH (a map without mmaps), never NOPATH.
    {
        Mesh none;
        bool asked = false;
        LocalNavMesh nav(none.provider(&asked));
        auto path = nav.calculatePath(2, 10, 10, 0, 50, 50, 0);
        assert(path.type == (kLocalPathNormal | kLocalPathNotUsingPath));
        assert(path.points.size() == 2 && !path.usable());
        assert(nav.stats().pendingTiles > 0);  // queued, not built inside the call
        assert(!asked);
        while (nav.pump(1000.0)) {}
        assert(asked);
        path = nav.calculatePath(2, 10, 10, 0, 50, 50, 0);
        assert(path.type == (kLocalPathNormal | kLocalPathNotUsingPath));
        assert(nav.stats().unknownTiles > 0 && nav.stats().residentTiles == 0);
        std::puts("ok no data -> shortcut");
    }

    // 2) A wall with a gap: the path goes through the gap.
    {
        Mesh m;
        m.floor(0, 0, 130, 130, 0);
        const float wx0 = 60, wx1 = 62, gy0 = 100, gy1 = 110;
        m.box(wx0, 0, 0, wx1, gy0, 6);
        m.box(wx0, gy1, 0, wx1, 130, 6);
        LocalNavMesh nav(m.provider());
        auto first = nav.calculatePath(1, 30, 20, 0, 95, 20, 0);
        assert(first.type & kLocalPathNotUsingPath);  // tiles not built yet
        buildAll(nav, 1, 0, 0, 130, 130);
        const auto st = nav.stats();
        assert(st.residentTiles >= 4);
        auto path = nav.calculatePath(1, 30, 20, 0, 95, 20, 0);
        std::printf("wall: type=0x%x points=%zu length=%.1f\n", path.type, path.points.size(), localPathLength(path.points));
        assert(path.type == kLocalPathNormal && path.usable());
        bool throughGap = false;
        for (size_t i = 1; i < path.points.size(); ++i) {
            assert(!segmentCrossesWall(path.points[i - 1], path.points[i], wx0 + 0.3f, wx1 - 0.3f, gy0, gy1));
            if (path.points[i].x > wx0 - 3 && path.points[i].x < wx1 + 3 && path.points[i].y > gy0 - 2 && path.points[i].y < gy1 + 2) throughGap = true;
        }
        assert(throughGap);
        assert(localPathLength(path.points) > 65.f + 50.f);  // a detour north to the gap and back
        const auto& last = path.points.back();
        assert(std::fabs(last.x - 95) < 1.5f && std::fabs(last.y - 20) < 1.5f);
        // findStraightPath (SetUseStraightPath): only the corners.
        LocalNavPathOptions straight; straight.straightPath = true;
        auto corners = nav.calculatePath(1, 30, 20, 0, 95, 20, 0, straight);
        assert(corners.usable() && corners.points.size() < path.points.size() && corners.points.size() >= 3);
        // SetPathLengthLimit(40): 10 points; this detour needs more -> the shortcut with PATHFIND_SHORT.
        LocalNavPathOptions limited; limited.pathLengthLimit = 40.f;
        auto shortPath = nav.calculatePath(1, 30, 20, 0, 95, 20, 0, limited);
        assert(shortPath.type & kLocalPathShort);
        // Same side, open ground: a direct path.
        auto direct = nav.calculatePath(1, 20, 20, 0, 40, 30, 0);
        assert(direct.type == kLocalPathNormal && direct.usable());
        assert(std::fabs(localPathLength(direct.points) - std::sqrt(500.f)) < 2.f);
        std::printf("tiles: resident=%zu bytes=%zu maxTileBytes=%zu maxTransient=%zu built=%zu lastMs=%.1f maxMs=%.1f avgMs=%.1f\n",
                    st.residentTiles, st.residentBytes, st.maxTileBytes, st.maxTransientBytes, st.builtTotal, st.lastBuildMs,
                    st.maxBuildMs, st.totalBuildMs / double(st.builtTotal));
        std::puts("ok wall with a gap");
    }

    // 3) A platform 4 yd up (higher than walkableClimb), reached by a ramp on its west side.
    {
        Mesh m;
        m.floor(0, 0, 130, 130, 0);
        m.box(80, 20, 0, 120, 60, 4);
        // Ramp x 50..80 over y 35..45, 0 -> 4 yd (about 7.6 degrees).
        {
            const int a = m.vert(50, 35, 0), b = m.vert(80, 35, 4), c = m.vert(80, 45, 4), d = m.vert(50, 45, 0);
            m.quad(a, b, c, d);
        }
        LocalNavMesh nav(m.provider());
        buildAll(nav, 1, 0, 0, 130, 130);
        auto path = nav.calculatePath(1, 100, 85, 0, 100, 40, 4);
        std::printf("ramp: type=0x%x points=%zu length=%.1f\n", path.type, path.points.size(), localPathLength(path.points));
        assert(path.type == kLocalPathNormal && path.usable());
        bool onRamp = false;
        for (const auto& p : path.points) if (p.x > 52 && p.x < 78 && p.y > 34 && p.y < 46 && p.z > 0.5f && p.z < 3.8f) onRamp = true;
        assert(onRamp);
        assert(std::fabs(path.points.back().z - 4.f) < 1.f);
        assert(localPathLength(path.points) > 45.f + 30.f);
        std::puts("ok ramp to a platform");
    }

    // 4) An enclosed yard: the target cannot be reached -> PATHFIND_INCOMPLETE ending at the closest reachable spot.
    {
        Mesh m;
        m.floor(0, 0, 130, 130, 0);
        m.box(70, 70, 0, 72, 110, 8); m.box(108, 70, 0, 110, 110, 8);
        m.box(70, 70, 0, 110, 72, 8); m.box(70, 108, 0, 110, 110, 8);
        LocalNavMesh nav(m.provider());
        buildAll(nav, 1, 0, 0, 130, 130);
        auto path = nav.calculatePath(1, 20, 20, 0, 90, 90, 0);
        std::printf("enclosed: type=0x%x points=%zu\n", path.type, path.points.size());
        assert(path.type & kLocalPathIncomplete);
        assert(!(path.points.back().x > 72 && path.points.back().x < 108 && path.points.back().y > 72 && path.points.back().y < 108));
        // forceDestination: the shortcut to the real end, PATHFIND_NORMAL | PATHFIND_NOT_USING_PATH.
        LocalNavPathOptions force; force.forceDestination = true;
        auto forced = nav.calculatePath(1, 20, 20, 0, 90, 90, 0, force);
        assert(forced.type == (kLocalPathNormal | kLocalPathNotUsingPath));
        assert(std::fabs(forced.points.back().x - 90) < 0.01f);
        std::puts("ok enclosed target");
    }

    // 5) A hole in the mesh (no floor at the end, nothing within 50 yd): NOPATH, or the shortcut for a flyer.
    {
        Mesh m;
        m.floor(0, 0, 60, 60, 0);
        LocalNavMesh nav(m.provider());
        buildAll(nav, 1, 0, 0, 130, 130);
        auto path = nav.calculatePath(1, 20, 20, 0, 120, 120, 200);
        assert(path.type == kLocalPathNoPath || (path.type & kLocalPathNotUsingPath));
        if (path.type == kLocalPathNoPath) {
            LocalNavPathOptions fly; fly.canFly = true;
            auto flown = nav.calculatePath(1, 20, 20, 0, 120, 120, 200, fly);
            assert(flown.type == (kLocalPathNormal | kLocalPathNotUsingPath));
        }
        std::puts("ok hole in the mesh");
    }

    // 5b) Asynchronous builds: Recast on the worker, pump() only gathers and adds; the same path comes out.
    {
        Mesh m;
        m.floor(0, 0, 130, 130, 0);
        m.box(60, 0, 0, 62, 100, 6);
        m.box(60, 110, 0, 62, 130, 6);
        LocalNavMesh nav(m.provider(), 48, true);
        nav.requestTiles(1, 0, 0, 130, 130);
        double worst = 0;
        for (int i = 0; i < 2000 && (nav.stats().pendingTiles || nav.stats().residentTiles < 4); ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            nav.pump(2.0);
            worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        auto path = nav.calculatePath(1, 30, 20, 0, 95, 20, 0);
        std::printf("async: resident=%zu unknown=%zu empty=%zu pending=%zu worst pump=%.2f ms type=0x%x\n", nav.stats().residentTiles, nav.stats().unknownTiles, nav.stats().emptyTiles, nav.stats().pendingTiles, worst, path.type); std::fflush(stdout);
        assert(nav.stats().residentTiles >= 4 && path.type == kLocalPathNormal && path.usable());
        std::puts("ok asynchronous builds");
    }

    // 5c) A river (NAV_WATER surface, no ground under it in the mesh) with a bridge to the north: a creature that can
    // enter water swims straight across, one that cannot takes the bridge (CreateFilter's NAV_WATER).
    {
        Mesh m;
        m.floor(0, 0, 60, 130, 0);
        m.floor(70, 0, 130, 130, 0);
        m.floor(60, 100, 70, 110, 0);  // the bridge
        const size_t before = m.v.size() / 3;
        Mesh w;
        w.floor(60, 0, 70, 100, 0.f, 5.f);
        w.floor(60, 110, 70, 130, 0.f, 5.f);
        std::vector<int> liquid;
        for (int t : w.t) liquid.push_back(int(before) + t);
        m.v.insert(m.v.end(), w.v.begin(), w.v.end());
        LocalNavGeometry provider = [&](uint32_t, const LocalNavBounds&, LocalNavGeometryData& out) {
            out.verts = m.v; out.tris = m.t; out.liquidTris = liquid;
            out.liquidAreas.assign(liquid.size() / 3, 0x08);
            return true;
        };
        LocalNavMesh nav(provider);
        buildAll(nav, 1, 0, 0, 130, 130);
        auto swim = nav.calculatePath(1, 30, 20, 0, 95, 20, 0);
        LocalNavPathOptions dry; dry.canEnterWater = false;
        auto walk = nav.calculatePath(1, 30, 20, 0, 95, 20, 0, dry);
        std::printf("river: swim type=0x%x length=%.1f, walk type=0x%x length=%.1f\n", swim.type, localPathLength(swim.points),
                    walk.type, localPathLength(walk.points));
        assert(swim.type == kLocalPathNormal && localPathLength(swim.points) < 75.f);
        assert(walk.type == kLocalPathNormal && localPathLength(walk.points) > 150.f);
        std::puts("ok river: swimmers cross, walkers take the bridge");
        // UpdateFilter: a walker standing in the river may path out through the water it is in.
        auto stuck = nav.calculatePath(1, 65, 20, 0, 95, 20, 0, dry);
        LocalNavPathOptions wet = dry; wet.sourceTerrain = 0x08;
        auto out = nav.calculatePath(1, 65, 20, 0, 95, 20, 0, wet);
        std::printf("in the river: dry type=0x%x, with its water type=0x%x length=%.1f\n", stuck.type, out.type, localPathLength(out.points));
        assert(!stuck.usable() || localPathLength(stuck.points) > 100.f);
        assert(out.type == kLocalPathNormal && localPathLength(out.points) < 35.f);
        std::puts("ok a unit in water may use the water it is in");
    }

    // 5d) mmaps-config's off-mesh connection in Blade's Edge Arena (map 562): two islands joined only by the rope link.
    {
        Mesh m;
        m.floor(6232, 254, 6262, 282, 11.f);
        m.floor(6200, 226, 6231.5f, 253, 11.f);
        LocalNavMesh nav(m.provider562());
        buildAll(nav, 562, 6195, 220, 6265, 285);
        auto path = nav.calculatePath(562, 6210, 240, 11, 6250, 270, 11);
        std::printf("off-mesh: type=0x%x points=%zu length=%.1f\n", path.type, path.points.size(), localPathLength(path.points));
        assert(path.type == kLocalPathNormal && path.usable());
        bool usedRope = false;
        for (const auto& p : path.points) if (std::fabs(p.x - 6230.16f) < 1.5f && std::fabs(p.y - 251.68f) < 1.5f) usedRope = true;
        assert(usedRope);
        std::puts("ok off-mesh connection");
    }

    // 6) The LRU keeps at most maxTiles built tiles.
    {
        Mesh m;
        m.floor(0, 0, 200, 200, 0, 20.f);
        LocalNavMesh nav(m.provider(), 4);
        buildAll(nav, 1, 0, 0, 199, 199);
        assert(nav.stats().residentTiles <= 4);
        std::printf("lru: resident=%zu built=%zu\n", nav.stats().residentTiles, nav.stats().builtTotal);
        std::puts("ok lru");
    }

    // 7) ShortenPathUntilDist.
    {
        std::vector<LocalPathPoint> p{{0, 0, 0}, {10, 0, 0}, {20, 0, 0}, {30, 0, 0}};
        localShortenPathUntilDist(p, {30, 0, 0}, 5.f);
        assert(p.size() == 4 && std::fabs(p.back().x - 25.f) < 0.01f);
        std::vector<LocalPathPoint> q{{0, 0, 0}, {10, 0, 0}, {20, 0, 0}};
        localShortenPathUntilDist(q, {20, 0, 0}, 15.f);
        assert(q.size() == 2 && std::fabs(q.back().x - 5.f) < 0.01f);
        std::puts("ok shorten path");
    }
    std::puts("local_navmesh_test: all passed");
    return 0;
}
