#include "game/local_arena_season_rewards.hpp"
#include <cassert>
#include <cstdio>
#include <map>

using namespace wowee::game;

// 4.1900 ArenaSeasonRewardDistributor::DistributeRewards and RewardTeamWithRewardGroup's 30 % participation rule.
static LocalArenaTeamState team(uint32_t id, uint8_t type, uint32_t rating, uint32_t games, std::vector<uint32_t> memberGames) {
    LocalArenaTeamState t; t.id = id; t.type = type; t.rating = rating; t.seasonGames = games; t.captain = uint64_t(id) * 100 + 1;
    for (size_t i = 0; i < memberGames.size(); ++i) {
        LocalArenaTeamMemberState m; m.guid = uint64_t(id) * 100 + 1 + i; m.seasonGames = memberGames[i]; t.members.push_back(m);
    }
    return t;
}
int main() {
    // Every season's groups: 8..2 have the rank-1 title, 1..8 the four percent bands; only the 0-0.5 % band mails a mount.
    for (const auto& g : kLocalArenaSeasonRewardGroups)
        assert((g.mount != nullptr) == (g.item != 0) && (g.criteria == LocalArenaSeasonCriteria::Absolute) == (g.minCriteria == 1 && g.maxCriteria == 1));
    // 200 teams with 30+ games: 0.5 % is place 1, 3 % places 2-6, 10 % places 7-20, 35 % places 21-70.
    std::vector<LocalArenaTeamState> teams;
    for (uint32_t i = 1; i <= 200; ++i) teams.push_back(team(i, 3, 3000 - i, 40, {40, 12, 11}));
    teams.push_back(team(500, 3, 4000, 29, {29}));            // the best rating but too few games: off the ladder
    teams.push_back(team(501, 2, 3500, 50, {50}));            // another bracket
    auto rewards = localArenaSeasonRewards(teams, 8, {3});
    std::map<uint32_t, std::vector<uint32_t>> byTeam;          // team -> achievements of its first member
    for (const auto& r : rewards) {
        assert(r.member % 100 != 3);                           // 11 of 40 games is 27.5 %: no reward
        if (r.member % 100 == 1) byTeam[r.team].push_back(r.group->achievement);
    }
    assert(!byTeam.count(500) && !byTeam.count(501));
    assert((byTeam[1] == std::vector<uint32_t>{2091, 4599}));  // Gladiator (0.5 % band), then the abs rank-1 title
    assert(byTeam[2] == std::vector<uint32_t>{2092} && byTeam[6] == std::vector<uint32_t>{2092});
    assert(byTeam[7] == std::vector<uint32_t>{2093} && byTeam[20] == std::vector<uint32_t>{2093});
    assert(byTeam[21] == std::vector<uint32_t>{2090} && byTeam[70] == std::vector<uint32_t>{2090} && !byTeam.count(71));
    // 12 of 40 games is exactly 30 %: rewarded. The mount letter goes to the rank-1 team's eligible members.
    size_t letters = 0;
    for (const auto& r : rewards) if (r.group->item) { ++letters; assert(r.team == 1 && r.group->item == 50435); }
    assert(letters == 2);
    // All brackets combined: team 501 leads the ladder.
    rewards = localArenaSeasonRewards(teams, 8, {});
    bool topIs501 = false;
    for (const auto& r : rewards) if (r.group->achievement == 4599) topIs501 = r.team == 501;
    assert(topIs501);
    // Season 1 has no rank-1 title; an unknown season rewards nobody.
    for (const auto& r : localArenaSeasonRewards(teams, 1, {3})) assert(r.group->achievement != 418);
    assert(localArenaSeasonRewards(teams, 9, {}).empty());
    assert(localArenaSeasonMailBody("Swift Nether Drake").find("this Swift Nether Drake.  May it serve you well.") != std::string::npos);
    std::puts("PASS arena season rewards: 30-game ladder per bracket, percent and absolute bands, 30 % participation, mount letters");
    return 0;
}
