#pragma once

#include "game/local_arena_rating.hpp"
#include "game/local_arena_mmr_policy.hpp"
#include "game/local_arena_score_snapshot.hpp"
#include "game/local_arena_teams.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <vector>

namespace wowee::game {

struct LocalArenaWeeklyAward {
    uint64_t guid = 0;
    uint64_t points = 0;
    bool operator==(const LocalArenaWeeklyAward&) const = default;
};

// Calculates the previous week's awards and resets only weekly counters.
// Character currencies are deliberately applied by the realm transaction that
// persists this staged team store and the new week-period receipt together.
inline bool settleLocalArenaWeek(LocalArenaTeamStore& teams,
                                std::vector<LocalArenaWeeklyAward>& awards,
                                const LocalArenaPointsPolicy& policy = {}) {
    if (!teams.valid() || !validLocalArenaPointsPolicy(policy)) return false;
    auto nextRows = teams.teams();
    std::vector<LocalArenaWeeklyAward> nextAwards;
    for (auto& team : nextRows) {
        for (auto& member : team.members) {
            if (localArenaPointsEligible(team.weekGames, member.weekGames, policy)) {
                uint32_t points = 0;
                if (!localArenaPointsForRating(team.type, team.rating, member.personalRating, policy, points))
                    return false;
                auto award = std::find_if(nextAwards.begin(), nextAwards.end(), [&](const auto& row) {
                    return row.guid == member.guid;
                });
                if (award == nextAwards.end()) nextAwards.push_back({member.guid, points});
                else award->points = std::max<uint64_t>(award->points, points);
            }
            member.weekGames = member.weekWins = 0;
        }
        team.weekGames = team.weekWins = 0;
    }
    std::sort(nextAwards.begin(), nextAwards.end(), [](const auto& a, const auto& b) { return a.guid < b.guid; });
    LocalArenaTeamStore validated;
    if (!validated.restore(teams.nextId(), std::move(nextRows))) return false;
    teams = std::move(validated);
    awards = std::move(nextAwards);
    return true;
}

// Applies only the durable team/member rating and match-counter portion of a
// result. Weekly currency awards remain a separate policy and transaction.
// The caller persists the changed teams and settled receipt in one realm save.
inline bool settleLocalArenaResult(LocalArenaTeamStore& teams, LocalArenaMatchResult& result,
                                   const LocalArenaRatingPolicy& policy = {},
                                   std::array<int32_t,2>* teamRatingChanges = nullptr,
                                   const LocalArenaMmrPolicy& mmrPolicy = {}) {
    if (!validLocalArenaMatchResult(result) || !result.rated || result.settled ||
        result.winner > 1 || !validLocalArenaRatingPolicy(policy) ||
        !validLocalArenaMmrPolicy(mmrPolicy)) return false;

    auto nextTeams = teams.teams();
    std::array<LocalArenaTeamState*, 2> sides{};
    std::array<uint32_t, 2> sideMmr=result.matchmakingRatings;
    std::array<bool, 2> hasMmr{result.matchmakingCaptured,result.matchmakingCaptured};
    std::array<std::vector<LocalArenaTeamMemberState*>, 2> participants;
    for (size_t side = 0; side < sides.size(); ++side) {
        const auto it = std::lower_bound(nextTeams.begin(), nextTeams.end(), result.teamIds[side],
            [](const auto& team, uint32_t id) { return team.id < id; });
        if (it == nextTeams.end() || it->id != result.teamIds[side] || it->type != result.arenaSize)
            return false;
        sides[side] = &*it;
    }

    for (const auto& row : result.rows) {
        const size_t side = row.identity.team;
        auto* team = sides[side];
        const auto member = std::find_if(team->members.begin(), team->members.end(), [&](const auto& m) {
            return m.guid == row.identity.guid;
        });
        if (member == team->members.end()) return false;
        if (!result.matchmakingCaptured) {
            // Legacy results have no queue-time values. Preserve the old
            // uniform-MMR admission contract; never invent a mixed average.
            if (!hasMmr[side]) { sideMmr[side] = member->matchmakerRating; hasMmr[side] = true; }
            else if (sideMmr[side] != member->matchmakerRating) return false;
        }
        if (member->weekGames == UINT32_MAX || member->seasonGames == UINT32_MAX) return false;
        participants[side].push_back(&*member);
    }
    for (size_t side = 0; side < sides.size(); ++side)
        if (!hasMmr[side] || participants[side].size() != result.arenaSize ||
            sides[side]->weekGames == UINT32_MAX || sides[side]->seasonGames == UINT32_MAX) return false;

    std::array<uint32_t, 2> priorTeamRating{},nextTeamRating{};
    for (size_t side = 0; side < sides.size(); ++side) {
        priorTeamRating[side]=sides[side]->rating;
        LocalArenaRatingChange change;
        if (!localArenaRatingChange(sides[side]->rating, sideMmr[side], sideMmr[1 - side],
                                    result.winner == side, policy, change)) return false;
        nextTeamRating[side] = std::min<uint32_t>(5000,
            localApplyArenaRatingDelta(sides[side]->rating, change.team));
    }

    // Validate every personal/MMR delta before mutating the staged team rows.
    struct MemberDelta { LocalArenaTeamMemberState* member; uint32_t personal, mmr; };
    std::array<std::vector<MemberDelta>, 2> deltas;
    for (size_t side = 0; side < sides.size(); ++side) {
        for (auto* member : participants[side]) {
            LocalArenaRatingChange change;
            if (!localArenaRatingChange(member->personalRating, sideMmr[side],
                                        sideMmr[1 - side], result.winner == side, policy, change)) return false;
            uint32_t nextMmr = 0;
            if (!localApplyArenaMemberMmr(member->matchmakerRating, member->maxMatchmakerRating,
                    nextTeamRating[side], change.matchmaker, result.winner == side, mmrPolicy, nextMmr)) return false;
            deltas[side].push_back({member,
                std::min<uint32_t>(5000, localApplyArenaRatingDelta(member->personalRating, change.team)),
                nextMmr});
        }
    }

    for (size_t side = 0; side < sides.size(); ++side) {
        auto& team = *sides[side];
        team.rating = nextTeamRating[side]; ++team.weekGames; ++team.seasonGames;
        if (result.winner == side) { ++team.weekWins; ++team.seasonWins; }
        for (const auto& delta : deltas[side]) {
            auto& member = *delta.member;
            member.personalRating = delta.personal;
            member.matchmakerRating = delta.mmr;
            member.maxMatchmakerRating = std::max(member.maxMatchmakerRating, member.matchmakerRating);
            ++member.weekGames; ++member.seasonGames;
            if (result.winner == side) { ++member.weekWins; ++member.seasonWins; }
        }
    }

    LocalArenaTeamStore validated;
    if (!validated.restore(teams.nextId(), std::move(nextTeams))) return false;
    teams = std::move(validated);
    if(teamRatingChanges)for(size_t side=0;side<2;++side)
        (*teamRatingChanges)[side]=int32_t(nextTeamRating[side])-int32_t(priorTeamRating[side]);
    result.settled = true;
    return true;
}

} // namespace wowee::game
