#pragma once
// the event_scripts the realm runs (tools/local_realm/generate_event_scripts.py):
// Map::ScriptsStart(sEventScripts, event, source, target) - each row after its delay
// in seconds: TEMP_SUMMON_CREATURE (10), KILL_CREDIT (8), QUEST_EXPLORED (7);
// RESPAWN_GAMEOBJECT (9): datalong the spawn guid, datalong2 its seconds,
// dataint its entry, the spawn's position and map.
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>

namespace wowee::game {

struct LocalEventScriptStep { uint32_t event, delayS, command, datalong, datalong2, dataint; float x, y, z, o; uint32_t map; };
inline constexpr LocalEventScriptStep kLocalEventScripts[] = {
#include "game/local_event_scripts_generated.inc"
};
inline constexpr uint32_t kLocalEventCommandSummon = 10, kLocalEventCommandKillCredit = 8, kLocalEventCommandQuestExplored = 7,
    kLocalEventCommandRespawnGameObject = 9, kLocalEventCommandRemoveAura = 14; // 4.1963 REMOVE_AURA
/// The rows of one event in their order (empty: the realm does not run it).
inline std::pair<const LocalEventScriptStep*, const LocalEventScriptStep*> localEventScript(uint32_t event) {
    const auto* first = std::lower_bound(std::begin(kLocalEventScripts), std::end(kLocalEventScripts), event,
        [](const LocalEventScriptStep& s, uint32_t e) { return s.event < e; });
    const auto* last = first;
    while (last != std::end(kLocalEventScripts) && last->event == event) ++last;
    return {first, last};
}

} // namespace wowee::game
