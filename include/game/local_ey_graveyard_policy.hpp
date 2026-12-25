#pragma once
#include "game/local_eye_of_the_storm.hpp"
#include <optional>

namespace wowee::game {
// AC 4e80596 BattlegroundEY::GetClosestGraveyard: the team's main graveyard
// first, then each tower the team controls in tower order; a strictly closer
// 3D distance replaces the choice. Requires the real graveyard records.
template<class Sites>
std::optional<uint32_t> localEyNearestControlledGraveyard(
    const LocalEyeOfTheStorm& state, LocalEyTeam team, float x, float y, float z, const Sites& sites) {
    if (state.finished() || (team != LocalEyTeam::Alliance && team != LocalEyTeam::Horde) ||
        !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return std::nullopt;
    std::optional<uint32_t> selected;
    double nearest = 0;
    const auto consider = [&](uint32_t id) {
        size_t count = 0;
        double distance = 0;
        for (const auto& site : sites) if (site.id == id) {
            ++count;
            if (site.mapId != kLocalEyeOfTheStormMap || !std::isfinite(site.x) ||
                !std::isfinite(site.y) || !std::isfinite(site.z)) return false;
            const double dx = double(site.x) - x, dy = double(site.y) - y, dz = double(site.z) - z;
            distance = dx * dx + dy * dy + dz * dz;
        }
        if (count != 1) return false;
        if (!selected || distance < nearest) { selected = id; nearest = distance; }
        return true;
    };
    if (!consider(kLocalEyStartingGraveyards[size_t(team)])) return std::nullopt;
    for (size_t t = 0; t < kLocalEyTowerCount; ++t)
        if (state.towers()[t].owner == team && !consider(kLocalEyTowerGraveyards[t])) return std::nullopt;
    return selected;
}
// EventTeamCapturedPoint: AddSpiritGuide(point, graveyard x/y/z, 3.124139) for the
// capturing team; EventTeamLostPoint deletes it (after RelocateDeadPlayers).
inline uint32_t localEyTowerSpiritGuideEntry(const LocalEyeOfTheStorm& state, size_t tower) {
    if (tower >= kLocalEyTowerCount || state.finished()) return 0;
    const auto owner = state.towers()[tower].owner;
    return owner == LocalEyTeam::Alliance ? 13116u : owner == LocalEyTeam::Horde ? 13117u : 0u;
}
inline constexpr float kLocalEyTowerSpiritGuideOrientation = 3.124139f;
} // namespace wowee::game
