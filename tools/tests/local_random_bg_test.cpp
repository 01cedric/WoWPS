// 4.968 the Random Battleground queue (battleground_template 32, BattlegroundMgr::CreateNewBattleground with
// GetRandomBG): ten against ten at level 80, one of the admitted battlegrounds drawn by weight, the queued
// profile kept as the match's identity.
#include "game/local_battleground_snapshot.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
static LocalBgProfile battleground(uint32_t id, uint32_t map, uint8_t minTeam, uint8_t maxTeam) {
    LocalBgProfile p; p.id = id; p.map = map; p.minTeam = minTeam; p.maxTeam = maxTeam; p.preparationMs = 120000;
    p.start = {{{map, 1, 2, 3, 0}, {map, 4, 5, 6, 0}}};
    p.brackets = {{10, 19}, {20, 79}, {80, 80}};
    return p;
}
static std::vector<LocalBgProfile> profiles() {
    LocalBgProfile random; random.id = kLocalRandomBattlegroundProfile; random.minTeam = random.maxTeam = 10;
    random.preparationMs = 120000; random.brackets = {{80, 80}}; random.pool = {{2, 1}, {30, 1}};
    return {battleground(2, 489, 5, 10), battleground(30, 628, 20, 40), random};
}
static std::vector<LocalBgActor> roster(size_t n) {
    std::vector<LocalBgActor> out;
    for (size_t i = 0; i < n; ++i) {
        LocalBgActor a; a.guid = i + 1; a.level = 80; a.faction = uint8_t(i % 2);
        a.online = a.human = a.alive = true; out.push_back(a);
    }
    return out;
}
int main() {
    std::string error;
    {   // an arena venue in a battleground pool, or an arena pool's battleground, is refused
        auto rows = profiles(); rows[0].arena = true; rows[0].minTeam = 0; rows[0].maxTeam = 5;
        LocalBattlegroundDirector d; assert(!d.install(rows, error));
        rows = profiles(); rows[2].brackets = {{70, 80}};       // a bracket a venue does not hold
        LocalBattlegroundDirector e; assert(!e.install(rows, error));
    }
    std::array<unsigned, 2> picks{};
    for (uint32_t seed = 0; seed < 40; ++seed) {
        LocalBattlegroundDirector d; assert(d.install(profiles(), error)); d.seedArenaRandom(seed);
        auto actors = roster(22);
        for (auto& a : actors) if (a.guid == 21 || a.guid == 22) a.level = 79;
        LocalBgActor low = actors[20];
        assert(!d.join(low.guid, kLocalRandomBattlegroundProfile, 0, false, {low.guid}, 1000, actors, error)); // level 80 only
        for (size_t i = 0; i < 20; ++i) assert(d.join(actors[i].guid, kLocalRandomBattlegroundProfile, 0, false, {actors[i].guid}, 1000, actors, error));
        const auto queued = localBgOwnerView(d, 1, 1000);
        assert(validLocalBgOwnerView(queued) && queued.slots.size() == 1 && !queued.slots.front().map);
        assert(d.update(1000, actors, error) && d.matches().size() == 1);
        const auto& match = d.matches().front(); const auto* venue = d.venue(match);
        assert(match.key.profile == kLocalRandomBattlegroundProfile && venue && venue->pool.empty() && !venue->arena);
        assert(d.queuedProfile(match)->id == kLocalRandomBattlegroundProfile && match.players.size() == 20);
        ++picks[venue->id == 2 ? 0 : 1];
        const auto invited = localBgOwnerView(d, 1, 1000);
        assert(validLocalBgOwnerView(invited) && invited.slots.front().map == venue->map);
    }
    assert(picks[0] && picks[1]);
    std::cout << "PASS random battleground: pooled battleground venues by weight, 10 vs 10 at level 80, queued identity kept, mapless queued view\n";
}
