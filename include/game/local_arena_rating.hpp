#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>

namespace wowee::game {

// AzerothCore's ArenaTeam rating policy (ArenaTeam.cpp), with its world.conf
// knobs made explicit. These values match the pinned core defaults; a realm
// may install different validated settings before enabling rated matches.
struct LocalArenaRatingPolicy {
    float winBelow1300 = 48.f;
    float winAtOrAbove1300 = 24.f;
    float loss = 24.f;
    float matchmaker = 24.f;
};

struct LocalArenaRatingChange {
    int32_t team = 0;
    int32_t matchmaker = 0;
};

// AzerothCore's ArenaTeam::GetPoints / UpdateArenaPointsHelper policy. Weekly
// distribution remains a separate transaction; this only computes eligibility
// and the amount for one team/member pair.
struct LocalArenaPointsPolicy {
    uint32_t season = 6;
    uint32_t minimumTeamGames = 10;
    uint32_t maximumCurrency = 10000;
    bool legacyCalculation = false;
    float allBracketsRate = 1.f;
    float twoVTwoRate = .76f;
    float threeVThreeRate = .88f;
};

inline bool validLocalArenaPointsPolicy(const LocalArenaPointsPolicy& p) {
    constexpr float maxRate = 1000.f;
    return p.maximumCurrency <= 1000000000u &&
        std::isfinite(p.allBracketsRate) && p.allBracketsRate >= 0.f && p.allBracketsRate <= maxRate &&
        std::isfinite(p.twoVTwoRate) && p.twoVTwoRate >= 0.f && p.twoVTwoRate <= maxRate &&
        std::isfinite(p.threeVThreeRate) && p.threeVThreeRate >= 0.f && p.threeVThreeRate <= maxRate;
}

inline bool localArenaPointsEligible(uint32_t teamWeekGames, uint32_t memberWeekGames,
                                     const LocalArenaPointsPolicy& p) {
    // A member cannot have played more games for one team this week than the
    // team itself. Reject corrupt snapshots instead of granting eligibility.
    if (!validLocalArenaPointsPolicy(p) || teamWeekGames < p.minimumTeamGames ||
        memberWeekGames > teamWeekGames) return false;
    // Preserve the source's float calculation and uint32 conversion exactly.
    const float required = std::ceil(float(teamWeekGames) * .3f);
    return std::isfinite(required) && required <= float(UINT32_MAX) &&
        memberWeekGames >= uint32_t(required);
}

// Returns the weekly points before the character currency cap is applied.
// AzerothCore truncates the positive floating result to uint32_t.
inline bool localArenaPointsForRating(uint8_t teamType, uint32_t teamRating,
                                      uint32_t memberPersonalRating,
                                      const LocalArenaPointsPolicy& p, uint32_t& out) {
    if (!validLocalArenaPointsPolicy(p) || (teamType != 2 && teamType != 3 && teamType != 5) ||
        teamRating > 5000 || memberPersonalRating > 5000) return false;
    const uint32_t rating = uint64_t(memberPersonalRating) + 150u < teamRating ? memberPersonalRating : teamRating;
    float points = 0.f;
    if (rating <= 1500) {
        points = p.season < 6 && !p.legacyCalculation ? float(rating) * .22f + 14.f : 344.f;
    } else {
        points = 1511.26f / (1.f + 1639.28f * std::exp(-.00412f * float(rating)));
    }
    if (teamType == 2) points *= p.twoVTwoRate;
    else if (teamType == 3) points *= p.threeVThreeRate;
    points *= p.allBracketsRate;
    if (!std::isfinite(points) || points < 0.f || points > float(UINT32_MAX)) return false;
    out = uint32_t(points);
    return true;
}

inline uint32_t localAddArenaPoints(uint32_t current, uint32_t award, uint32_t cap) {
    return uint32_t(std::min<uint64_t>(cap, uint64_t(current) + award));
}

inline bool validLocalArenaRatingPolicy(const LocalArenaRatingPolicy& p) {
    constexpr float maxModifier = 1000.f;
    for (const float value : {p.winBelow1300, p.winAtOrAbove1300, p.loss, p.matchmaker})
        if (!std::isfinite(value) || value < 0.f || value > maxModifier) return false;
    return true;
}

inline float localArenaChanceAgainst(uint32_t ownRating, uint32_t opponentRating) {
    const float difference = float(opponentRating) - float(ownRating);
    return 1.f / (1.f + std::exp(std::log(10.f) * difference / 650.f));
}

// Computes, but does not apply, the team and queue-MMR deltas. Callers must
// commit the two teams, participating members, currency and match-id receipt
// atomically; this pure function is not reward or exactly-once authority.
inline bool localArenaRatingChange(uint32_t ownTeamRating, uint32_t ownMatchmakerRating,
                                  uint32_t opponentMatchmakerRating, bool won,
                                  const LocalArenaRatingPolicy& policy,
                                  LocalArenaRatingChange& out) {
    if (!validLocalArenaRatingPolicy(policy)) return false;
    const float chance = localArenaChanceAgainst(ownTeamRating, opponentMatchmakerRating);
    float teamDelta = 0.f;
    if (won) {
        if (ownTeamRating < 1300) {
            float modifier = policy.winBelow1300;
            if (ownTeamRating >= 1000)
                modifier = (modifier / 2.f) + (modifier / 2.f) *
                    (1300.f - float(ownTeamRating)) / 300.f;
            teamDelta = modifier * (1.f - chance);
        } else {
            teamDelta = policy.winAtOrAbove1300 * (1.f - chance);
        }
    } else {
        teamDelta = policy.loss * -chance;
    }
    const float mmrChance = localArenaChanceAgainst(ownMatchmakerRating, opponentMatchmakerRating);
    const float mmrDelta = (won ? 1.f - mmrChance : -mmrChance) * policy.matchmaker;
    const double teamRounded = std::ceil(double(teamDelta));
    const double mmrRounded = std::ceil(double(mmrDelta));
    if (!std::isfinite(teamRounded) || !std::isfinite(mmrRounded) ||
        teamRounded < std::numeric_limits<int32_t>::min() || teamRounded > std::numeric_limits<int32_t>::max() ||
        mmrRounded < std::numeric_limits<int32_t>::min() || mmrRounded > std::numeric_limits<int32_t>::max()) return false;
    out = {int32_t(teamRounded), int32_t(mmrRounded)};
    return true;
}

inline uint32_t localApplyArenaRatingDelta(uint32_t rating, int32_t delta) {
    const int64_t next = int64_t(rating) + delta;
    return next <= 0 ? 0u : next > UINT32_MAX ? UINT32_MAX : uint32_t(next);
}

} // namespace wowee::game
