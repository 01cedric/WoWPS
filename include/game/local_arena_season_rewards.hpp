#pragma once
#include "game/local_arena_teams.hpp"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace wowee::game {
// ArenaSeasonMgr::RewardTeamsForTheSeason, AzerothCore 4e80596 (ArenaSeasonRewardsDistributor.cpp).
// - The ladder: the teams of the chosen brackets (ArenaTeamFilter) with at least 30 season games, by rating, best
//   first.
// - A "pct" reward group covers ladder places [min% x teams, max% x teams); an "abs" group covers places min..max
//   (counting from 1).
// - Each member of a rewarded team who played at least 30 % of the team's season games gets the group's mail
//   (gold and items, from King Dond, creature 18897) and its achievements, offline members too.
// The rows are arena_season_reward_group and arena_season_reward. Mail template texts are MailTemplate.dbc's
// (rows 211, 262, 266, 267, 286, 287) and seasons 1-2 carry their own text; all of them say the same words but the
// mount's name.
enum class LocalArenaSeasonCriteria : uint8_t { Percent, Absolute };
struct LocalArenaSeasonRewardGroup {
    uint8_t season;
    LocalArenaSeasonCriteria criteria;
    float minCriteria, maxCriteria;
    uint32_t mailTemplate;     // 0: the group's own text (or no mail without items and gold)
    const char* mount;         // the mount the letter names (nullptr: no letter)
    uint32_t gold;
    uint32_t item;             // arena_season_reward 'item' (0: none)
    uint32_t achievement;      // arena_season_reward 'achievement'
};
inline constexpr LocalArenaSeasonRewardGroup kLocalArenaSeasonRewardGroups[] = {
    {8, LocalArenaSeasonCriteria::Absolute, 1, 1, 0, nullptr, 0, 0, 4599},
    {8, LocalArenaSeasonCriteria::Percent, 0, 0.5f, 287, "Wrathful Gladiator's Frost Wyrm", 0, 50435, 2091},
    {8, LocalArenaSeasonCriteria::Percent, 0.5f, 3, 0, nullptr, 0, 0, 2092},
    {8, LocalArenaSeasonCriteria::Percent, 3, 10, 0, nullptr, 0, 0, 2093},
    {8, LocalArenaSeasonCriteria::Percent, 10, 35, 0, nullptr, 0, 0, 2090},
    {7, LocalArenaSeasonCriteria::Absolute, 1, 1, 0, nullptr, 0, 0, 3758},
    {7, LocalArenaSeasonCriteria::Percent, 0, 0.5f, 286, "Relentless Gladiator's Frost Wyrm", 0, 47840, 2091},
    {7, LocalArenaSeasonCriteria::Percent, 0.5f, 3, 0, nullptr, 0, 0, 2092},
    {7, LocalArenaSeasonCriteria::Percent, 3, 10, 0, nullptr, 0, 0, 2093},
    {7, LocalArenaSeasonCriteria::Percent, 10, 35, 0, nullptr, 0, 0, 2090},
    {6, LocalArenaSeasonCriteria::Absolute, 1, 1, 0, nullptr, 0, 0, 3436},
    {6, LocalArenaSeasonCriteria::Percent, 0, 0.5f, 267, "Furious Gladiator's Frost Wyrm", 0, 46171, 2091},
    {6, LocalArenaSeasonCriteria::Percent, 0.5f, 3, 0, nullptr, 0, 0, 2092},
    {6, LocalArenaSeasonCriteria::Percent, 3, 10, 0, nullptr, 0, 0, 2093},
    {6, LocalArenaSeasonCriteria::Percent, 10, 35, 0, nullptr, 0, 0, 2090},
    {5, LocalArenaSeasonCriteria::Absolute, 1, 1, 0, nullptr, 0, 0, 3336},
    {5, LocalArenaSeasonCriteria::Percent, 0, 0.5f, 266, "Deadly Gladiator's Frost Wyrm", 0, 46708, 2091},
    {5, LocalArenaSeasonCriteria::Percent, 0.5f, 3, 0, nullptr, 0, 0, 2092},
    {5, LocalArenaSeasonCriteria::Percent, 3, 10, 0, nullptr, 0, 0, 2093},
    {5, LocalArenaSeasonCriteria::Percent, 10, 35, 0, nullptr, 0, 0, 2090},
    {4, LocalArenaSeasonCriteria::Absolute, 1, 1, 0, nullptr, 0, 0, 420},
    {4, LocalArenaSeasonCriteria::Percent, 0, 0.5f, 262, "Brutal Nether Drake", 0, 43516, 2091},
    {4, LocalArenaSeasonCriteria::Percent, 0.5f, 3, 0, nullptr, 0, 0, 2092},
    {4, LocalArenaSeasonCriteria::Percent, 3, 10, 0, nullptr, 0, 0, 2093},
    {4, LocalArenaSeasonCriteria::Percent, 10, 35, 0, nullptr, 0, 0, 2090},
    {3, LocalArenaSeasonCriteria::Absolute, 1, 1, 0, nullptr, 0, 0, 419},
    {3, LocalArenaSeasonCriteria::Percent, 0, 0.5f, 211, "Vengeful Nether Drake", 0, 37676, 2091},
    {3, LocalArenaSeasonCriteria::Percent, 0.5f, 3, 0, nullptr, 0, 0, 2092},
    {3, LocalArenaSeasonCriteria::Percent, 3, 10, 0, nullptr, 0, 0, 2093},
    {3, LocalArenaSeasonCriteria::Percent, 10, 35, 0, nullptr, 0, 0, 2090},
    {2, LocalArenaSeasonCriteria::Absolute, 1, 1, 0, nullptr, 0, 0, 418},
    {2, LocalArenaSeasonCriteria::Percent, 0, 0.5f, 0, "Merciless Nether Drake", 0, 34092, 2091},
    {2, LocalArenaSeasonCriteria::Percent, 0.5f, 3, 0, nullptr, 0, 0, 2092},
    {2, LocalArenaSeasonCriteria::Percent, 3, 10, 0, nullptr, 0, 0, 2093},
    {2, LocalArenaSeasonCriteria::Percent, 10, 35, 0, nullptr, 0, 0, 2090},
    {1, LocalArenaSeasonCriteria::Percent, 0, 0.5f, 0, "Swift Nether Drake", 0, 30609, 2091},
    {1, LocalArenaSeasonCriteria::Percent, 0.5f, 3, 0, nullptr, 0, 0, 2092},
    {1, LocalArenaSeasonCriteria::Percent, 3, 10, 0, nullptr, 0, 0, 2093},
    {1, LocalArenaSeasonCriteria::Percent, 10, 35, 0, nullptr, 0, 0, 2090},
};
inline constexpr uint32_t kLocalArenaSeasonMailSender = 18897;           // King Dond
inline constexpr uint8_t kLocalArenaCurrentSeason = 8;                   // active_arena_season (characters base data)
inline constexpr uint32_t kLocalArenaSeasonMinTeamGames = 30;            // minRequiredGames
inline constexpr float kLocalArenaSeasonMinMemberPct = 30;               // minPctTeamGamesForMemberToGetReward
inline constexpr const char* kLocalArenaSeasonMailSubject = "Congratulations!";
inline std::string localArenaSeasonMailBody(const char* mount) {
    return std::string("On behalf of the Steamwheedle Fighting Circuit, we congratulate you for your successes in this arena "
                       "season.$B$BIn recognition of your skill and savagery, we hereby bestow upon you this ") + mount +
           ".  May it serve you well.";
}

/// One member's share of one reward group.
struct LocalArenaSeasonReward { uint64_t member = 0; uint32_t team = 0; const LocalArenaSeasonRewardGroup* group = nullptr; };

/// ArenaSeasonRewardDistributor::DistributeRewards for `season` over the teams whose bracket (2, 3 or 5) is in
/// `brackets` (ArenaTeamFilter; empty means all), with RewardTeamWithRewardGroup's participation rule per member.
inline std::vector<LocalArenaSeasonReward> localArenaSeasonRewards(const std::vector<LocalArenaTeamState>& teams, uint8_t season,
                                                                   const std::vector<uint8_t>& brackets) {
    std::vector<const LocalArenaTeamState*> ladder;
    for (const auto& t : teams)
        if (t.seasonGames >= kLocalArenaSeasonMinTeamGames &&
            (brackets.empty() || std::find(brackets.begin(), brackets.end(), t.type) != brackets.end()))
            ladder.push_back(&t);
    // std::sort by rating, best first (ties by id, so a host replays the same ladder).
    std::sort(ladder.begin(), ladder.end(), [](const auto* a, const auto* b) {
        return a->rating != b->rating ? a->rating > b->rating : a->id < b->id;
    });
    std::vector<LocalArenaSeasonReward> out;
    const auto reward = [&](const LocalArenaTeamState& team, const LocalArenaSeasonRewardGroup& group) {
        if (!team.seasonGames) return;
        for (const auto& m : team.members)
            if (float(m.seasonGames) / float(team.seasonGames) * 100.0f >= kLocalArenaSeasonMinMemberPct)
                out.push_back({m.guid, team.id, &group});
    };
    const size_t total = ladder.size();
    // The percent groups first, then the absolute ones, each in table order.
    for (const auto criteria : {LocalArenaSeasonCriteria::Percent, LocalArenaSeasonCriteria::Absolute})
        for (const auto& g : kLocalArenaSeasonRewardGroups) {
            if (g.season != season || g.criteria != criteria) continue;
            size_t minIndex, maxIndex;
            if (criteria == LocalArenaSeasonCriteria::Percent) {
                minIndex = size_t(g.minCriteria * float(total) / 100.0f);
                maxIndex = size_t(g.maxCriteria * float(total) / 100.0f);
            } else {
                minIndex = size_t(g.minCriteria) - 1;   // the top team is index 0
                maxIndex = size_t(g.maxCriteria);
            }
            minIndex = std::min(minIndex, total); maxIndex = std::min(maxIndex, total);
            for (size_t i = minIndex; i < maxIndex; ++i) reward(*ladder[i], g);
        }
    return out;
}
} // namespace wowee::game
