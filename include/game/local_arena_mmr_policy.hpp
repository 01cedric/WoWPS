#pragma once

#include <algorithm>
#include <cstdint>

namespace wowee::game {

// AzerothCore ArenaTeamMember::ModifyMatchmakerRating / MemberWon.
// This is an explicit server policy, not evidence of original retail behavior.
struct LocalArenaMmrPolicy {
    uint32_t maximumDrop = 500;
};

inline bool validLocalArenaMmrPolicy(const LocalArenaMmrPolicy& policy) {
    return policy.maximumDrop <= 5000;
}

// Applies the shared side delta to one participant's own MMR. The caller
// atomically persists both the resulting MMR and its updated historical max.
// Failed validation never publishes an output.
inline bool localApplyArenaMemberMmr(uint32_t current, uint32_t historicalMax,
                                     uint32_t teamRatingAfter, int32_t delta,
                                     bool won, const LocalArenaMmrPolicy& policy,
                                     uint32_t& output) {
    if (!validLocalArenaMmrPolicy(policy) || current > 5000 || historicalMax > 5000 ||
        current > historicalMax || teamRatingAfter > 5000 ||
        (won ? delta < 0 : delta > 0)) return false;
    int64_t applied = delta;
    if (won) {
        // Already above/equal to team rating: keep MMR, do not lower it.
        applied = current < teamRatingAfter ?
            std::min<int64_t>(applied, int64_t(teamRatingAfter) - current) : 0;
    } else if (delta < 0) {
        // A legacy member already below the floor is not raised by a loss.
        const int64_t allowed = int64_t(historicalMax) - policy.maximumDrop - current;
        applied = std::min<int64_t>(std::max<int64_t>(allowed, applied), 0);
    }
    output = uint32_t(std::clamp<int64_t>(int64_t(current) + applied, 0, 5000));
    return true;
}

} // namespace wowee::game
