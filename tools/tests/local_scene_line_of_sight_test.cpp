// 4.1659 P03 line of sight from the authority's loaded scene: LocalCollisionData's scene sampler
// (local_line_of_sight.hpp), localSceneFirstHit, and the gates that ask them - against synthetic geometry.
#include "game/local_line_of_sight.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>

using namespace wowee::game;

namespace {
int failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}

/// A synthetic scene: one wall in the plane x = wallX spanning |y| <= halfWidth and loZ <= z <= hiZ, on map 0 only.
struct WallScene {
    float wallX = 5.f, halfWidth = 20.f, loZ = -20.f, hiZ = 20.f;
    int calls = 0;
    /// Whether the first d yards of the segment (x1,y1,z1)->(x2,y2,z2) cross the wall - the renderer's segmentBlocked.
    bool blockedPrefix(float x1, float y1, float z1, float x2, float y2, float z2, float d) {
        ++calls;
        const float length = std::sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1) + (z2 - z1) * (z2 - z1));
        if (length <= 0.f) return false;
        const float ex = x1 + (x2 - x1) * (d / length);
        if ((x1 - wallX) * (ex - wallX) > 0.f || x1 == ex) return false; // both ends on one side
        const float t = (wallX - x1) / (ex - x1);
        const float y = y1 + (y2 - y1) * (d / length) * t, z = z1 + (z2 - z1) * (d / length) * t;
        return std::fabs(y) <= halfWidth && z >= loZ && z <= hiZ;
    }
    LocalLineOfSightSampler sampler() {
        return [this](uint32_t mapId, float x1, float y1, float z1, float x2, float y2, float z2, bool) -> std::optional<float> {
            if (mapId != 0) return std::nullopt; // not the host's loaded map
            const float length = std::sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1) + (z2 - z1) * (z2 - z1));
            return localSceneFirstHit(length, [&](float d) { return blockedPrefix(x1, y1, z1, x2, y2, z2, d); });
        };
    }
};

void firstHit() {
    WallScene scene;
    const auto blocked = [&](float d) { return scene.blockedPrefix(0, 0, 0, 10, 0, 0, d); };
    const float hit = localSceneFirstHit(10.f, blocked);
    expect(hit <= 5.f && hit >= 5.f - kLocalLineOfSightSampleSlack, "the first hit lands just short of the wall at x=5");
    expect(localSceneFirstHit(4.f, [&](float d) { return scene.blockedPrefix(0, 0, 0, 4, 0, 0, d); }) == 4.f,
           "a clear segment reports its whole length");
    expect(localSceneFirstHit(0.f, blocked) == 0.f, "a degenerate segment reports zero");
    scene.calls = 0;
    localSceneFirstHit(400.f, [&](float d) { return scene.blockedPrefix(0, 0, 0, 400, 0, 0, d); });
    expect(scene.calls <= 13, "the search asks at most thirteen times");
}

void sampledLineOfSight() {
    WallScene scene;
    LocalCollisionData data;
    expect(data.inert() && !data.answers(0), "without pack or sampler nothing answers");
    data.setSampler(scene.sampler());
    expect(!data.inert() && data.answers(0) && data.answers(7) && data.empty(),
           "a sampler alone answers for every map, with no pack installed");
    expect(!data.isInLineOfSight(0, 0, 0, 2, 10, 0, 2, true), "the sampled wall blocks a ray across it");
    expect(data.isInLineOfSight(0, 0, 0, 2, 4.f, 0, 2, true), "a ray short of the wall is visible");
    expect(data.isInLineOfSight(0, 0, 25, 2, 10, 25, 2, true), "a ray beside the wall's extent is visible");
    expect(data.isInLineOfSight(0, 0, 0, 30, 10, 0, 30, true), "a ray above the wall's extent is visible");
    expect(data.isInLineOfSight(1, 0, 0, 2, 10, 0, 2, true), "a map the scene does not know stays visible");
    // A target standing against the wall on the near side is not hidden behind it.
    expect(data.isInLineOfSight(0, 0, 0, 2, 4.95f, 0, 2, true), "a target an inch in front of the wall is visible");

    const float hit = data.firstHitDistance(0, 0, 0, 2, 10, 0, 2, false);
    expect(hit <= 5.f && hit >= 4.85f, "firstHitDistance stops at the sampled wall");
    expect(data.firstHitDistance(1, 0, 0, 2, 10, 0, 2, false) == 10.f, "and runs the whole way where the scene is unknown");

    // The gates: a player against a creature (hit sphere) and two players.
    expect(!localLineOfSightReady(&data, 0, 0, 0, 0, 10, 0, 0, 0.389f), "the cast gate sees the wall through the sampler");
    expect(localLineOfSightReady(&data, 0, 0, 0, 0, 4, 0, 0, 0.389f), "and lets a near target through");
    expect(!localLineOfSightReadyPlayers(&data, 0, 0, 0, 0, 10, 0, 0), "the player-to-player gate too");
    expect(localLineOfSightReadyPlayers(&data, 1, 0, 0, 0, 10, 0, 0), "but not on an unknown map");
}

void packTakesPrecedence() {
    WallScene scene;
    LocalCollisionData data;
    data.setSampler(scene.sampler());
    // An installed tile on map 0 with no wall in the way: the pack answers, the sampler is not asked.
    LocalCollisionTile tile;
    tile.mapId = 0; tile.tileX = 32; tile.tileY = 32;
    tile.vertices = {{100.f, -1.f, 0.f}, {100.f, 1.f, 0.f}, {100.f, 1.f, 1.f}};
    tile.triangles = {{0, 1, 2, 0}};
    tile.buildTree();
    data.adopt(std::move(tile));
    scene.calls = 0;
    expect(data.isInLineOfSight(0, 0, 0, 2, 10, 0, 2, true), "a covering pack answers for its map");
    expect(scene.calls == 0, "and the scene sampler is not consulted there");
    expect(data.isInLineOfSight(3, 0, 0, 2, 10, 0, 2, true),
           "another map still goes to the sampler, which does not know it: visible");
}

void copiesKeepTheSampler() {
    WallScene scene;
    LocalCollisionData data;
    data.setSampler(scene.sampler());
    const LocalCollisionData copy = data;
    expect(!copy.isInLineOfSight(0, 0, 0, 2, 10, 0, 2, true), "a copied collision state keeps its scene sampler");
    LocalCollisionData cleared;
    cleared.setSampler(copy.sampler());
    cleared.setSampler({});
    expect(cleared.inert(), "an emptied sampler makes the state inert again");
}
} // namespace

int main() {
    firstHit();
    sampledLineOfSight();
    packTakesPrecedence();
    copiesKeepTheSampler();
    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return EXIT_FAILURE; }
    std::puts("PASS scene line of sight");
    return EXIT_SUCCESS;
}
