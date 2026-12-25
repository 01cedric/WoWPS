#pragma once
#include "game/local_arathi_basin.hpp"
#include <optional>

namespace wowee::game {
// AC 4e80596 BattlegroundAB::GetClosestGraveyard: start base first, then
// owned nodes in node order; strictly closer XY distance replaces the choice.
// Requires real validated graveyard records from the caller, never node/banner
// coordinates as a fabricated substitute. Guide/queue integration is separate.
template<class Sites>
std::optional<uint32_t> localAbNearestControlledGraveyard(
    const LocalArathiBasin& state, LocalAbTeam team, float x, float y, const Sites& sites) {
    if (!state.active() || state.finished() ||
        (team != LocalAbTeam::Alliance && team != LocalAbTeam::Horde) ||
        !std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
    std::optional<uint32_t> selected;
    double nearest = 0;
    const auto consider = [&](uint32_t id) {
        size_t count = 0;
        double distance = 0;
        for (const auto& site : sites) if (site.id == id) {
            ++count;
            if (site.mapId != kLocalArathiBasinMap || !std::isfinite(site.x) ||
                !std::isfinite(site.y) || !std::isfinite(site.z)) return false;
            const double dx = double(site.x) - x, dy = double(site.y) - y;
            distance = dx * dx + dy * dy;
        }
        if (count != 1) return false;
        if (!selected || distance < nearest) { selected = id; nearest = distance; }
        return true;
    };
    if (!consider(kLocalAbStartingGraveyards[static_cast<size_t>(team)])) return std::nullopt;
    for (size_t i = 0; i < state.nodes().size(); ++i) {
        const auto& node = state.nodes()[i];
        const auto occupied = team == LocalAbTeam::Alliance ?
            LocalAbNodePhase::AllianceOccupied : LocalAbNodePhase::HordeOccupied;
        if (node.owner == team && node.phase == occupied &&
            !consider(kLocalAbNodeGraveyards[i])) return std::nullopt;
    }
    return selected;
}
} // namespace wowee::game
