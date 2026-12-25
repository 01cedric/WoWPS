#pragma once
#include <algorithm>
#include "game/local_gameplay.hpp"
#include "game/local_graveyard_sites.hpp"
#include "local_wsg_objectives_fixture.hpp"
// Explicit authored templates: IDs/flags and grave coordinates are pinned;
// model IDs/names/health are synthetic inputs, not Original visual evidence.
inline void addAuthoredBgSpiritTemplates(wowee::game::LocalWorldContent& content) {
    for(uint32_t side=0;side<2;++side) {
        wowee::game::LocalNpcDefinition guide;guide.id=13116+side;guide.displayId=100+side;
        guide.health=100;guide.level=60;guide.npcFlags=0x8000;
        guide.unitFlags=side?4928u:832u; // Pinned template flags, including immunity to PC/NPC.
        guide.name=side?"Authored Horde Guide":"Authored Alliance Guide";
        content.npcs.push_back(guide);
    }
    std::sort(content.npcs.begin(),content.npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
}
