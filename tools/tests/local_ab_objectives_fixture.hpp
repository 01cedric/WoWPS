#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_arathi_basin.hpp"
// Authored software inputs only. IDs/positions are pinned server data;
// these displays/names/scales do not establish Original-DBC/visual acceptance.
inline std::vector<wowee::game::LocalFactionReputationBase> authoredAbReputationBases() {
    wowee::game::LocalFactionReputationBase alliance,horde;
    alliance.factionId=509;horde.factionId=510;
    alliance.raceMasks[0]=horde.raceMasks[0]=0xffffffffu;
    return {alliance,horde}; // Authored zero bases, NOT imported Faction.dbc evidence.
}
inline void addAuthoredAbObjectives(wowee::game::LocalWorldContent& content) {
    const std::array<uint32_t,9> entries={180087,180088,180089,180090,180091,180058,180060,180059,180061};
    for(size_t i=0;i<entries.size();++i) {
        wowee::game::LocalObjectTemplate row;row.entry=entries[i];row.type=10;
        row.displayId=500+uint32_t(i);row.size=1;row.name="Authored AB banner";
        content.objectTemplates[row.entry]=std::move(row);
    }
}
