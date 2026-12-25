#pragma once
// script_waypoint of the admitted escort ports (tools/local_realm/generate_npc_spell_profiles.py):
// SystemMgr::LoadScriptWaypoints - the path npc_escortAI::FillPointMovementListForCreature loads, by creature
// entry and point. The closing row (entry 0) only keeps the table from being empty.
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>

namespace wowee::game {

struct LocalScriptWaypoint { uint32_t entry, point; float x, y, z; uint32_t waitMs; };
inline constexpr LocalScriptWaypoint kLocalScriptWaypoints[] = {
#include "game/local_script_waypoints_generated.inc"
    {0u, 0u, 0.f, 0.f, 0.f, 0u},
};
/// The creature's points in their order (empty: no path).
inline std::pair<const LocalScriptWaypoint*, const LocalScriptWaypoint*> localScriptWaypoints(uint32_t entry) {
    const auto* end = std::end(kLocalScriptWaypoints) - 1;
    const auto* first = std::find_if(std::begin(kLocalScriptWaypoints), end, [&](const LocalScriptWaypoint& w) { return w.entry == entry; });
    const auto* last = first;
    while (entry && last != end && last->entry == entry) ++last;
    return {first, last};
}

} // namespace wowee::game
