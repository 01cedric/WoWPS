#pragma once
// Area exploration as Player::CheckAreaExploreAndOutdoor keeps it: the PLAYER_EXPLORED_ZONES bit of the area's
// exploreFlag, the experience of its area_level from exploration_basexp, and the WorldMapOverlay areas an EXPLORE_AREA
// criteria names (tools/local_realm/generate_exploration.py).
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>

namespace wowee::game {

struct LocalExploreArea { uint32_t area, exploreFlag, areaLevel; };
struct LocalExploreOverlay { uint32_t overlay; uint32_t areas[4]; };
inline constexpr LocalExploreArea kLocalExploreAreas[] = {
#define LOCAL_EXPLORE_AREAS
#include "game/local_exploration_generated.inc"
#undef LOCAL_EXPLORE_AREAS
};
inline constexpr LocalExploreOverlay kLocalExploreOverlays[] = {
#define LOCAL_EXPLORE_OVERLAYS
#include "game/local_exploration_generated.inc"
#undef LOCAL_EXPLORE_OVERLAYS
};
inline constexpr uint32_t kLocalExploreBaseXp[] = {
#define LOCAL_EXPLORE_BASE_XP
#include "game/local_exploration_generated.inc"
#undef LOCAL_EXPLORE_BASE_XP
};
inline constexpr size_t kLocalExploredZoneWords = 128; // PLAYER_EXPLORED_ZONES_SIZE

inline const LocalExploreArea* localExploreArea(uint32_t area) {
    const auto* end = std::end(kLocalExploreAreas);
    const auto* it = std::lower_bound(std::begin(kLocalExploreAreas), end, area, [](const LocalExploreArea& r, uint32_t k) { return r.area < k; });
    return it != end && it->area == area ? it : nullptr;
}
inline const LocalExploreOverlay* localExploreOverlay(uint32_t overlay) {
    const auto* end = std::end(kLocalExploreOverlays);
    const auto* it = std::lower_bound(std::begin(kLocalExploreOverlays), end, overlay, [](const LocalExploreOverlay& r, uint32_t k) { return r.overlay < k; });
    return it != end && it->overlay == overlay ? it : nullptr;
}
inline bool localAreaExplored(const std::array<uint32_t, kLocalExploredZoneWords>& zones, uint32_t area) {
    const auto* a = localExploreArea(area);
    return a && (zones[a->exploreFlag / 32] >> (a->exploreFlag % 32) & 1u);
}
/// ObjectMgr::GetBaseXP.
inline uint32_t localExploreBaseXp(uint32_t level) { return level < std::size(kLocalExploreBaseXp) ? kLocalExploreBaseXp[level] : 0; }
/// The CheckAreaExploreAndOutdoor experience of a newly explored area (0 at the level cap or for an area of no level).
/// `rate` is RATE_XP_EXPLORE (Rate.XP.Explore, 1 by default): uint32(GetBaseXP(...) [* percent / 100] * rate).
inline uint32_t localExplorationXp(uint32_t playerLevel, uint32_t areaLevel, float rate = 1.0f) {
    if (!areaLevel || playerLevel >= 80) return 0;
    const auto rated = [&](uint32_t xp) { return rate == 1.0f ? xp : uint32_t(float(xp) * rate); };
    const int32_t diff = int32_t(playerLevel) - int32_t(areaLevel);
    if (diff < -5) return rated(localExploreBaseXp(playerLevel + 5));
    if (diff > 5) {
        const int32_t percent = std::clamp(100 - (diff - 5) * 5, 0, 100);
        return rated(localExploreBaseXp(areaLevel) * uint32_t(percent) / 100);
    }
    return rated(localExploreBaseXp(areaLevel));
}

} // namespace wowee::game
