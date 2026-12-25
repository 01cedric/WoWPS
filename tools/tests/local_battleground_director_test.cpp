#include "game/local_battleground.hpp"
#include <cassert>
#include <cstdio>
using namespace wowee::game;

static LocalBgProfile profile(uint32_t id = 2, bool arena = false) {
    LocalBgProfile p; p.id = id; p.map = arena ? 559 : 489; p.arena = arena;
    p.minTeam = arena ? 0 : 5; p.maxTeam = arena ? 5 : 10;
    p.preparationMs = arena ? 60000 : 120000;
    p.start = {{{p.map, 1, 2, 3, 0}, {p.map, 4, 5, 6, 0}}};
    p.brackets = {{10, 19}, {20, 29}, {30, 39}, {40, 49}, {50, 59}, {60, 69}, {70, 79}, {80, 80}};
    return p; // Authored coordinates, never a WorldSafeLocs/DBC proof.
}
static std::vector<LocalBgActor> roster(size_t n) {
    std::vector<LocalBgActor> out;
    for (size_t i = 0; i < n; ++i) {
        LocalBgActor a; a.guid = i + 1; a.level = 80; a.faction = uint8_t(i % 2);
        a.online = a.human = a.alive = true; out.push_back(a);
    }
    return out;
}
static void queueAll(LocalBattlegroundDirector& d, const std::vector<LocalBgActor>& actors,
                     uint32_t id, uint8_t size = 0, uint64_t now = 0) {
    std::string e;
    for (const auto& a : actors) assert(d.join(a.guid, id, size, false, {a.guid}, now, actors, e));
}
static void acceptAll(LocalBattlegroundDirector& d, uint64_t id, uint64_t now,
                      const std::vector<LocalBgActor>& actors) {
    std::string e;
    const auto players = d.matches().front().players;
    for (const auto& p : players) assert(d.answer(p.guid, id, true, now, actors, e));
}
static void parties(std::vector<LocalBgActor>& actors, size_t begin, size_t n,
                    uint64_t party, uint8_t faction, uint64_t arenaTeam = 0, uint32_t mmr = 0) {
    for (size_t i = begin; i < begin + n; ++i) {
        actors[i].party = party; actors[i].leader = actors[begin].guid;
        actors[i].faction = faction; actors[i].arenaTeam = arenaTeam; actors[i].matchmakingRating = mmr;
    }
}
static void joinParty(LocalBattlegroundDirector& d, const std::vector<LocalBgActor>& actors,
                      size_t begin, size_t n, uint32_t type, uint8_t size = 0,
                      bool rated = false, uint64_t now = 0) {
    std::string e; std::vector<uint64_t> members;
    for (size_t i = begin; i < begin + n; ++i) members.push_back(actors[i].guid);
    assert(d.join(actors[begin].guid, type, size, rated, members, now, actors, e));
}
int main() {
    std::string error;
    {
        LocalBattlegroundDirector d;
        assert(!d.install({}, error));
        auto p = profile(); p.start[1].x = std::numeric_limits<float>::quiet_NaN();
        assert(!d.install({p}, error)); assert(d.profiles().empty());
        p = profile(); p.brackets[1].minLevel = 19; assert(!d.install({p}, error));
        assert(!d.install({profile(), profile()}, error));
        assert(d.install({profile()}, error));
        auto actors = roster(10); actors[0].human = false;
        assert(!d.join(1, 2, 0, false, {1}, 0, actors, error));
        actors[0].human = true; actors[0].deserter = true;
        assert(!d.join(1, 2, 0, false, {1}, 0, actors, error));
        actors[0].deserter = false; actors[0].worldEntryBlocked = true;
        assert(!d.join(1, 2, 0, false, {1}, 0, actors, error));
        actors[0].worldEntryBlocked = false;
        auto duplicate = actors; duplicate.push_back(actors[0]);
        assert(!d.join(1, 2, 0, false, {1}, 0, duplicate, error));
        assert(!d.join(1, 2, 0, false, {1, 1}, 0, actors, error));
        assert(!d.join(1, 2, 2, false, {1}, 0, actors, error));
        queueAll(d, actors, 2);
        assert(!d.install({profile()}, error));
        assert(!d.join(1, 2, 0, false, {1}, 0, actors, error));
        assert(d.update(0, actors, error));
        assert(d.matches().size() == 1 && d.matches()[0].players.size() == 10 && d.queues().empty());
        const auto id = d.matches()[0].id;
        assert(!d.answer(42, id, true, 0, actors, error));
        assert(!d.answer(1, id + 1, true, 0, actors, error));
        assert(!d.finish(id, 0, 0));
        acceptAll(d, id, 1, actors);
        assert(d.matches()[0].phase == LocalBgPhase::Preparing);
        assert(!d.update(0, actors, error));
        assert(d.update(120000, actors, error)); assert(d.matches()[0].phase == LocalBgPhase::Preparing);
        assert(d.update(120001, actors, error)); assert(d.matches()[0].phase == LocalBgPhase::Preparing);
        assert(!d.acknowledgeEntry(42, id)); assert(!d.acknowledgeEntry(1, id + 1));
        for (const auto& p : d.matches()[0].players) assert(d.acknowledgeEntry(p.guid, id));
        assert(d.update(120001, actors, error)); assert(d.matches()[0].phase == LocalBgPhase::Active);
        auto incompleteRoster=actors;incompleteRoster.erase(incompleteRoster.begin()+1);
        assert(!d.leaveMatch(2,id,120001,incompleteRoster,error));
        actors[0].inCombat=true;
        const auto beforeLeave=d.revision();
        assert(!d.leaveMatch(1,id,120001,actors,error));
        assert(d.revision()==beforeLeave && !d.matches()[0].players[0].departed);
        actors[0].inCombat=false;
        assert(d.leaveMatch(1,id,120001,actors,error));
        assert(d.matches()[0].players[0].departed);
        assert(d.finish(id, 1, 120001)); const auto rev = d.revision();
        assert(!d.finish(id, 0, 120001) && d.revision() == rev);
        assert(d.leaveMatch(2,id,120001,actors,error)); // completion-phase exit is allowed.
        const auto completedPlayer=std::find_if(d.matches()[0].players.begin(),d.matches()[0].players.end(),
            [](const auto& p){return p.guid==2;});
        assert(completedPlayer!=d.matches()[0].players.end()&&completedPlayer->departed);
        assert(d.update(240000, actors, error)); assert(!d.matches().empty());
        assert(d.update(240001, actors, error)); assert(d.matches().empty());
        std::puts("PASS admitted WSG5v5 lifecycle, clocks, stale/foreign actions and idempotent host end");
    }
    {
        LocalBattlegroundDirector d; assert(d.install({profile()}, error));
        auto actors = roster(8); queueAll(d, actors, 2);
        assert(d.update(0, actors, error)); assert(d.matches().empty()); // No bots/lowered min.
        actors = roster(10);
        assert(d.join(9, 2, 0, false, {9}, 0, actors, error));
        assert(d.join(10, 2, 0, false, {10}, 0, actors, error));
        assert(d.update(0, actors, error)); const auto id = d.matches()[0].id;
        assert(d.answer(1, id, true, 1, actors, error));
        assert(!d.answer(2, id, true, 60000, actors, error));
        assert(d.update(60000, actors, error)); assert(d.matches().empty());
        assert(d.queues().size() == 1 && d.queues()[0].members[0] == 1 && d.queues()[0].queuedAt == 0);
        assert(!d.leaveQueue(2, d.queues()[0].ticket, error));
        assert(d.leaveQueue(1, d.queues()[0].ticket, error));
        std::puts("PASS original-profile minimum preserved, exact invitation expiry, accepted-group requeue");
    }
    {
        LocalBattlegroundDirector d;assert(d.install({profile()},error));auto actors=roster(10);
        queueAll(d,actors,2);assert(d.update(0,actors,error));const auto id=d.matches()[0].id;
        const auto player1=std::find_if(d.matches()[0].players.begin(),d.matches()[0].players.end(),
            [](const auto& p){return p.guid==1;});
        assert(player1!=d.matches()[0].players.end());
        const auto player1Index=static_cast<size_t>(player1-d.matches()[0].players.begin());
        actors[0].inCombat=true;const auto combatRevision=d.revision();
        assert(!d.answer(1,id,false,1,actors,error));
        assert(d.revision()==combatRevision&&d.matches().size()==1&&!d.matches()[0].players[player1Index].accepted);
        actors[0].inCombat=false;actors[0].controlled=true;const auto controlledRevision=d.revision();
        assert(!d.answer(1,id,false,1,actors,error));assert(d.revision()==controlledRevision&&d.matches().size()==1);
        actors[0].controlled=false;actors[0].frozen=true;
        assert(!d.answer(1,id,true,1,actors,error));assert(d.matches().size()==1&&!d.matches()[0].players[player1Index].accepted);
        assert(d.answer(1,id,false,1,actors,error));assert(d.matches().empty());
        std::puts("PASS combat/vehicle control block both invitation answers; freeze blocks only accept and failures are atomic");
    }
    {
        LocalBattlegroundDirector d; assert(d.install({profile()}, error)); auto actors = roster(10);
        parties(actors, 0, 5, 11, 0); parties(actors, 5, 5, 12, 1);
        assert(!d.join(2, 2, 0, false, {1, 2, 3, 4, 5}, 0, actors, error));
        assert(!d.join(1, 2, 0, false, {1, 2, 3, 4}, 0, actors, error));
        actors[4].lfg = true;
        assert(!d.join(1, 2, 0, false, {1, 2, 3, 4, 5}, 0, actors, error));
        assert(d.queues().empty()); actors[4].lfg = false;
        joinParty(d, actors, 0, 5, 2); joinParty(d, actors, 5, 5, 2);
        assert(d.update(0, actors, error)); const auto id = d.matches()[0].id;
        assert(d.answer(1, id, false, 1, actors, error));
        assert(d.matches().empty() && d.queues().size() == 1 && d.queues()[0].leader == 6);
        assert(d.leaveQueue(7, d.queues()[0].ticket, error)); assert(d.queues().empty());
        joinParty(d, actors, 0, 5, 2, 0, false, 1); joinParty(d, actors, 5, 5, 2, 0, false, 1);
        actors[4].leader = 2; assert(d.update(2, actors, error));
        assert(d.matches().empty() && d.queues().size() == 1);
        std::puts("PASS atomic whole-party admission, member cancel, leader-change pruning and decline");
    }
    {
        for (uint8_t size : {2, 3, 5}) {
            LocalBattlegroundDirector d; assert(d.install({profile(4, true)}, error));
            auto actors = roster(size * 2); for (auto& a : actors) a.faction = 0;
            queueAll(d, actors, 4, size); assert(d.update(0, actors, error));
            assert(d.matches().size() == 1 && d.matches()[0].players.size() == size * 2);
            size_t team0 = 0; for (const auto& a : d.matches()[0].players) team0 += a.team == 0;
            assert(team0 == size);
        }
        LocalBattlegroundDirector d; assert(d.install({profile(4, true)}, error));
        auto actors = roster(10); parties(actors, 0, 3, 11, 0); parties(actors, 3, 2, 12, 0);
        parties(actors, 5, 3, 13, 0); parties(actors, 8, 2, 14, 0);
        joinParty(d, actors, 0, 3, 4, 5); joinParty(d, actors, 3, 2, 4, 5);
        joinParty(d, actors, 5, 3, 4, 5); joinParty(d, actors, 8, 2, 4, 5);
        assert(d.update(0, actors, error)); assert(d.matches()[0].players.size() == 10);
        for (const auto& group : d.matches()[0].groups) {
            int team = -1;
            for (const auto& a : d.matches()[0].players) if (std::find(group.members.begin(), group.members.end(), a.guid) != group.members.end()) {
                if (team < 0) team = a.team; else assert(team == a.team);
            }
        }
        auto id = d.matches()[0].id; acceptAll(d, id, 1, actors); actors[0].online = false;
        assert(d.update(2, actors, error)); assert(d.matches().empty());
        std::puts("PASS same-faction2v2/3v3/5v5, exact disjoint party partition and preparation disconnect");
    }
    {
        LocalBattlegroundDirector d; assert(d.install({profile(4, true)}, error)); auto actors = roster(4);
        parties(actors, 0, 2, 1, 0, 100, 1000); parties(actors, 2, 2, 2, 0, 200, 1500);
        joinParty(d, actors, 0, 2, 4, 2, true); joinParty(d, actors, 2, 2, 4, 2, true);
        assert(d.update(0, actors, error)); assert(d.matches().empty());
        assert(d.update(240000, actors, error)); assert(d.matches().size() == 1);
        const auto id = d.matches()[0].id; assert(d.answer(1, id, false, 240001, actors, error));
        assert(d.queues().size() == 1); actors[0].arenaTeam = actors[1].arenaTeam = 200;
        actors[0].matchmakingRating = actors[1].matchmakingRating = 1500;
        joinParty(d, actors, 0, 2, 4, 2, true, 240001);
        assert(d.update(240001, actors, error)); assert(d.matches().empty());
        std::puts("PASS rated full-team queue, bounded wait expansion and no own-arena-team opponent");
    }
    {
        LocalBattlegroundDirector d; assert(d.install({profile(4, true)}, error)); auto actors = roster(4);
        for (auto& actor : actors) {
            actor.arenaAuthority[0] = {actor.guid <= 2 ? 100u : 200u, actor.guid <= 2 ? 1000u : 1500u};
            actor.arenaAuthority[1] = {actor.guid <= 2 ? 300u : 400u, actor.guid <= 2 ? 2100u : 2200u};
        }
        parties(actors, 0, 2, 11, 0); parties(actors, 2, 2, 12, 0);
        joinParty(d, actors, 0, 2, 4, 2, true);
        joinParty(d, actors, 2, 2, 4, 2, true);
        assert(d.queues().size() == 2 && d.queues()[0].arenaTeam == 100 &&
               d.queues()[0].matchmakingRating == 1000 && d.queues()[1].arenaTeam == 200 &&
               d.queues()[1].matchmakingRating == 1500);
        // A 3v3 queue may not borrow this character's valid 2v2 identity.
        assert(!d.join(1, 4, 3, true, {1}, 0, actors, error));
        // Authority is rechecked at invitation time and stale membership cancels safely.
        assert(d.update(0, actors, error)); assert(d.matches().empty());
        assert(d.update(240000, actors, error)); assert(d.matches().size() == 1);
        const auto id = d.matches()[0].id;
        actors[0].arenaAuthority[0] = {};
        assert(!d.answer(1, id, true, 240001, actors, error));
        assert(d.matches().size() == 1 && d.matches()[0].players[0].accepted == false);
        assert(d.update(240001, actors, error));
        assert(d.matches().empty() && d.queues().empty());
        std::puts("PASS bracket-specific persisted Arena authority, MMR and stale invitation revalidation");
    }
    {
        LocalBattlegroundDirector d; assert(d.install({profile(4, true)}, error)); auto actors = roster(5);
        parties(actors, 0, 2, 11, 0, 100, 1000); parties(actors, 2, 2, 12, 0, 200, 1500);
        actors[1].matchmakingRating = 2001;
        actors[4].arenaTeam = 100; actors[4].matchmakingRating = 5000; // Bench member, not queued.
        assert(d.join(1, 4, 2, true, {2,1}, 0, actors, error));
        assert(d.queues()[0].matchmakingRating == 1500);
        assert((d.queues()[0].memberMatchmakingRatings == std::vector<uint32_t>{1000,2001}));
        joinParty(d, actors, 2, 2, 4, 2, true);
        assert(d.update(0, actors, error)); assert(d.matches().size() == 1);
        const auto id = d.matches()[0].id;
        // Preserve the same average while changing both members: must still reject stale authority.
        actors[0].matchmakingRating = 1001; actors[1].matchmakingRating = 2000;
        assert(!d.answer(1, id, true, 1, actors, error));
        assert(d.update(1, actors, error)); assert(d.matches().empty());
        LocalBattlegroundDirector bounds; assert(bounds.install({profile(4,true)},error));
        actors[0].matchmakingRating = 5001;
        assert(!bounds.join(1,4,2,true,{1,2},0,actors,error)); assert(bounds.queues().empty());
        std::puts("PASS heterogeneous queued-member MMR floor-average, bench exclusion, canonical snapshots and same-average stale-member rejection");
    }
    {
        LocalBattlegroundDirector d; assert(d.install({profile(1), profile(2), profile(3), profile(7)}, error));
        auto actors = roster(100);
        for (const auto& a : actors) for (uint32_t type : {1u, 2u, 3u})
            assert(d.join(a.guid, type, 0, false, {a.guid}, 0, actors, error));
        assert(d.queues().size() == 300);
        assert(!d.join(1, 7, 0, false, {1}, 0, actors, error));
        assert(d.update(0, actors, error));
        assert(d.matches().size() == 5); //100 real actors, no duplicate participants across queues.
        std::vector<uint64_t> all;
        for (const auto& m : d.matches()) for (const auto& a : m.players) all.push_back(a.guid);
        std::sort(all.begin(), all.end()); assert(all.size() == 100);
        assert(std::adjacent_find(all.begin(), all.end()) == all.end());
        std::puts("PASS 100-owner/300-slot bound and exclusive invitations across three concurrent queues");
    }
    {
        LocalBattlegroundDirector d; assert(d.install({profile()}, error)); auto actors = roster(10);
        parties(actors, 0, 5, 11, 0); parties(actors, 5, 5, 12, 1);
        actors[1].alive = false;
        assert(d.join(2, 2, 0, false, {2}, 0, actors, error)); // Dead, nonleader, solo in an existing party.
        assert(d.queues()[0].party == 0 && d.queues()[0].members.size() == 1);
        for (const auto& a : actors) if (a.guid != 2) assert(d.join(a.guid, 2, 0, false, {a.guid}, 0, actors, error));
        assert(d.update(0, actors, error)); const auto id = d.matches()[0].id;
        actors[1].inCombat = true; assert(!d.answer(2, id, true, 1, actors, error));
        actors[1].inCombat = false; actors[1].frozen = true; assert(!d.answer(2, id, true, 1, actors, error));
        actors[1].frozen = false; actors[1].controlled = true; assert(!d.answer(2, id, true, 1, actors, error));
        actors[1].controlled = false; assert(d.answer(2, id, true, 1, actors, error));
        assert(!d.acknowledgeEntry(2, id)); // Realm must restore health/transfer before preparing/entry gate.
        std::puts("PASS dead/nonleader solo queues within a party; combat/freeze/control only block entry");
    }
    {
        // Exhaustively compare whole-party matching with a separate brute-force
        // three-choice assignment (unused/team0/team1), not the production DP.
        for (size_t a = 1; a <= 5; ++a) for (size_t b = 1; b <= 5; ++b)
        for (size_t c = 1; c <= 5; ++c) for (size_t e = 1; e <= 5; ++e) {
            const std::array<size_t, 4> sizes{a, b, c, e}; bool feasible = false;
            for (size_t code = 0; code < 81; ++code) {
                size_t v = code, t0 = 0, t1 = 0;
                for (auto n : sizes) { const size_t side = v % 3; v /= 3; if (side == 1) t0 += n; if (side == 2) t1 += n; }
                feasible = feasible || (t0 == 5 && t1 == 5);
            }
            LocalBattlegroundDirector d; assert(d.install({profile(4, true)}, error));
            auto actors = roster(a + b + c + e); size_t begin = 0; uint64_t party = 1;
            for (auto n : sizes) {
                if (n > 1) parties(actors, begin, n, party++, 0);
                actors[begin].faction = 0;
                joinParty(d, actors, begin, n, 4, 5); begin += n;
            }
            assert(d.update(0, actors, error));
            assert(!d.matches().empty() == feasible);
        }
        std::puts("PASS 625 exhaustive whole-party5v5 partitions against independent brute-force oracle");
    }
    return 0;
}
