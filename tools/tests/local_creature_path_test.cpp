// 4.1899 P03 creature movement on PathGenerator's path (LocalGameplay::setPathSampler, local_navmesh.hpp): the chase
// walks the path's points instead of the straight line; PATHFIND_NOPATH holds the creature and counts the victim as
// unreachable (ChaseMovementGenerator::DispatchSplineToPosition -> SetCannotReachTarget -> the evade timer); an answer
// without a usable path (no tiles, no data) keeps the straight step. The sampler here is a stub with authored paths.
#include "local_group_rewards_fixture.hpp"
#include <cmath>
#include <iostream>
using namespace wowee;

namespace {
struct Fixture {
    std::shared_ptr<LocalWorldContent> c = rewardContent();
    LocalGameplay game;
    LocalRealmPlayer p = rewardPlayer(1);
    std::vector<LocalRealmPlayer*> players() { return {&p}; }
    const LocalRealmNpc& npc() { for (const auto& n : game.npcs()) if (n.guid == 10) return n; std::abort(); }
    explicit Fixture(LocalPathSampler sampler) {
        c->npcs[0].health = 1000000;
        game.useContent(c);
        game.setPathSampler(std::move(sampler));
        p.level = 80; p.health = p.maxHealth = 1000000;
        auto n = rewardNpc(10);
        n.health = n.maxHealth = 1000000; n.level = 80;
        n.x = n.homeX = 40.f; n.y = n.homeY = 0.f;
        game.setRemoteNpcs({n});
        game.tick(.01f, players());
        std::string why;
        p.globalCooldownMs = 0;
        assert(game.execute(p, {LocalAction::CastSpell, 10, 1}, players(), why));  // pulls the creature
    }
    void advance(float seconds) { for (float left = seconds; left > 0; left -= .25f) game.tick(.25f, players()); }
};
}  // namespace

int main() {
    // 1) A detour: the path goes through (20, 25); the creature leaves the straight line toward it.
    {
        int asked = 0;
        Fixture f([&](uint32_t, float x, float y, float z, float dx, float dy, float dz, const LocalNavPathOptions&) {
            ++asked;
            LocalNavPath path;
            path.type = kLocalPathNormal;
            if (x > 20.5f && y < 24.f) path.points = {{x, y, z}, {20.f, 25.f, 0.f}, {dx, dy, dz}};
            else path.points = {{x, y, z}, {dx, dy, dz}};
            path.actualEnd = path.points.back();
            return path;
        });
        float maxY = 0;
        for (int i = 0; i < 40; ++i) { f.advance(.25f); maxY = std::max(maxY, f.npc().y); }
        std::cout << "detour: asked=" << asked << " maxY=" << maxY << " at (" << f.npc().x << ", " << f.npc().y << ")\n";
        assert(asked > 0);
        assert(maxY > 10.f);                       // the straight chase never leaves y = 0
        assert(std::hypot(f.npc().x, f.npc().y) < 6.f);  // and it still reached its victim
        std::cout << "ok chase walks the path\n";
    }
    // 2) No usable path (tiles not built: PATHFIND_NOT_USING_PATH): the straight step from before.
    {
        Fixture f([](uint32_t, float x, float y, float z, float dx, float dy, float dz, const LocalNavPathOptions&) {
            LocalNavPath path;
            path.type = kLocalPathNormal | kLocalPathNotUsingPath;
            path.points = {{x, y, z}, {dx, dy, dz}};
            return path;
        });
        float maxY = 0;
        for (int i = 0; i < 40; ++i) { f.advance(.25f); maxY = std::max(maxY, std::fabs(f.npc().y)); }
        assert(maxY < 0.01f && std::hypot(f.npc().x, f.npc().y) < 6.f);
        std::cout << "ok no usable path keeps the straight chase\n";
    }
    // 3) PATHFIND_NOPATH: the creature holds, the victim counts as unreachable, the evade timer ends the chase.
    {
        Fixture f([](uint32_t, float x, float y, float z, float dx, float dy, float dz, const LocalNavPathOptions&) {
            LocalNavPath path;
            path.type = kLocalPathNoPath;
            path.points = {{x, y, z}, {dx, dy, dz}};
            return path;
        });
        f.advance(1.f);
        const float x1 = f.npc().x;
        f.advance(2.f);
        std::cout << "nopath: x after 1 s " << x1 << ", after 3 s " << f.npc().x << " target=" << f.npc().targetGuid << "\n";
        assert(std::fabs(f.npc().x - x1) < 0.01f && x1 > 35.f);  // held where the path failed
        f.advance(12.f);
        std::cout << "nopath: after 15 s target=" << f.npc().targetGuid << " at x=" << f.npc().x << "\n";
        assert(f.npc().targetGuid == 0);  // CombatManager's 10 s evade timer on an unreachable victim
        std::cout << "ok no path: held, unreachable, evaded\n";
    }
    // A detour sampler: any path whose straight line crosses x = 20 between y = -5 and 5 goes through (20, 25).
    const auto detour = [](int* asked) {
        return [asked](uint32_t, float x, float y, float z, float dx, float dy, float dz, const LocalNavPathOptions&) {
            if (asked) ++*asked;
            LocalNavPath path;
            path.type = kLocalPathNormal;
            const bool crosses = (x - 20.f) * (dx - 20.f) < 0.f && std::fabs(y) < 5.f && std::fabs(dy) < 5.f;
            if (crosses) path.points = {{x, y, z}, {20.f, 25.f, 0.f}, {dx, dy, dz}};
            else path.points = {{x, y, z}, {dx, dy, dz}};
            path.actualEnd = path.points.back();
            return path;
        };
    };
    // 4) Patrol waypoints (WaypointMovementGenerator): the walk to the next node takes the path.
    {
        int asked = 0;
        auto c = rewardContent();
        c->npcs[0].health = 1000000;
        c->waypointPaths[777] = {{0.f, 0.f, 0.f}, {40.f, 0.f, 0.f}};
        c->waypointPaths[777][0].id = 1; c->waypointPaths[777][1].id = 2;
        LocalGameplay game;
        game.useContent(c);
        game.setPathSampler(detour(&asked));
        LocalRealmPlayer p = rewardPlayer(1);
        p.x = 20; p.y = -40;  // near enough to keep the creature updating; it is not hostile
        auto n = rewardNpc(10);
        n.hostile = false; n.health = n.maxHealth = 1000000;
        n.npcDefaultMotion = 2; n.patrolPathId = 777; n.patrolReached = true;  // StartMove on the first update
        game.setRemoteNpcs({n});
        std::vector<LocalRealmPlayer*> players{&p};
        float maxY = 0, maxX = 0;
        for (int i = 0; i < 160; ++i) {
            game.tick(.25f, players);
            for (const auto& m : game.npcs()) if (m.guid == 10) { maxY = std::max(maxY, m.y); maxX = std::max(maxX, m.x); }
        }
        std::cout << "patrol: asked=" << asked << " maxX=" << maxX << " maxY=" << maxY << std::endl;
        assert(asked > 0 && maxY > 10.f && maxX > 35.f);
        std::cout << "ok patrol walks the path to its nodes\n";
    }
    // 5) Fleeing (FleeingMovementGenerator): the run away from the victim takes the path to a point 15 yd off.
    {
        int asked = 0;
        Fixture f(detour(&asked));
        auto& n = const_cast<LocalRealmNpc&>(f.npc());
        n.x = 10.f; n.y = 0.f; n.fleeMode = 2; n.fleeMs = 3000;  // the victim at (0, 0): away is +x, across x = 20
        const int before = asked;
        float maxY = 0;
        for (int i = 0; i < 8; ++i) { f.advance(.25f); maxY = std::max(maxY, f.npc().y); }
        std::cout << "flee: asked=" << (asked - before) << " maxY=" << maxY << " at (" << f.npc().x << ", " << f.npc().y << ")\n";
        assert(asked > before && maxY > 3.f);
        std::cout << "ok fleeing takes the path\n";
    }
    // 6) Confused (ConfusedMovementGenerator): PATHFIND_NOPATH holds the creature and retries.
    {
        int asked = 0;
        Fixture f([&](uint32_t, float x, float y, float z, float dx, float dy, float dz, const LocalNavPathOptions&) {
            ++asked;
            LocalNavPath path;
            path.type = kLocalPathNoPath;
            path.points = {{x, y, z}, {dx, dy, dz}};
            return path;
        });
        auto& n = const_cast<LocalRealmNpc&>(f.npc());
        LocalNpcControl confuse;
        confuse.spellId = 1; confuse.remainingMs = 10000; confuse.kind = uint8_t(LocalNpcControlKind::Confuse);
        confuse.casterGuid = f.p.guid; confuse.casterRevision = f.p.positionRevision;  // held while its caster stays
        n.controls.push_back(confuse);
        const float x0 = f.npc().x, y0 = f.npc().y;
        const int before = asked;
        f.advance(4.f);
        std::cout << "confused: asked=" << (asked - before) << " moved=" << std::hypot(f.npc().x - x0, f.npc().y - y0) << " confused=" << f.npc().controls.size() << std::endl;
        assert(asked - before >= 2 && std::hypot(f.npc().x - x0, f.npc().y - y0) < 0.01f);
        std::cout << "ok confused: no path holds and retries\n";
    }
    std::cout << "local_creature_path_test: all passed\n";
    return 0;
}
