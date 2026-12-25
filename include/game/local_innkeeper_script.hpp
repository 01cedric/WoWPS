#pragma once
// npc_innkeeper (World/npc_innkeeper.cpp), the ScriptName of these creature_template entries. OnGossipHello: while
// Hallow's End (game event 12) runs and the character lacks Tricked or Treated (24755), menu 342's option 0 ("Trick or
// Treat!"); the quest list of a quest giver; menu 9733's option 2 (the goods) of a vendor and option 1 (the inn) of an
// innkeeper; the text of Player::GetGossipTextId(creature). OnGossipSelect of the event option: the character casts
// Tricked or Treated on itself (a DUMMY aura for an hour, the mark that hides the option) and the innkeeper casts Trick
// (24714) or Treat (24715) at it on roll_chance_i(50). Trick's spell_linked_spell 24750 is spell_hallows_end_trick
// (localItemRandomCostume's row); Treat is CREATE_ITEM of the Treat Bag (20393). The other options close the page and
// open the vendor list or bind the home, as the option types do here. The casts are trickOrTreat's (local_npc_smart.inc).
#include "game/local_holiday.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace wowee::game {
inline constexpr uint32_t kLocalInnkeeperHallowsEndEvent = 12, kLocalInnkeeperEventMenu = 342, kLocalInnkeeperMenu = 9733;
inline constexpr uint32_t kLocalInnkeeperScriptEntries[] = {
    6778u,7733u,7737u,9501u,11106u,14731u,16602u,16739u,17553u,18245u,18251u,18649u,18905u,18906u,18913u,19046u,19232u,19352u,
    19531u,19571u,21088u,21110u,21744u,21746u,22922u,23143u,23731u,23937u,24033u,24208u,25036u,25245u,26375u,26596u,26709u,
    26985u,27042u,27052u,27125u,27148u,27174u,27187u,27950u,28038u,28686u,28687u,28791u,29532u,29583u,29963u,30005u,30308u,
    31115u,31433u,31557u,32411u,32413u,32418u};
inline bool localInnkeeperScript(uint32_t entry) {
    return std::binary_search(std::begin(kLocalInnkeeperScriptEntries), std::end(kLocalInnkeeperScriptEntries), entry);
}
}
