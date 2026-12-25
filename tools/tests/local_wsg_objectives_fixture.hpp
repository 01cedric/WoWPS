#pragma once
#include "game/local_wsg_objectives.hpp"
#include "game/local_wsg_spell_metadata.hpp"
#include "game/local_wsg_static_spawns.hpp"
#include <algorithm>
// Explicit synthetic software fixture: Original entries/types/base positions
// are pinned, but displays/names/debuff duration and trigger volumes are authored.
// Never count these as real DBC/MPQ/collision/PS4 acceptance.
inline void addAuthoredWsgObjectives(wowee::game::LocalWorldContent& content) {
    for(size_t side=0;side<2;++side)for(unsigned drop=0;drop<2;++drop) {
        wowee::game::LocalObjectTemplate row;row.entry=drop?wowee::game::kLocalWsgDropEntries[side]:wowee::game::kLocalWsgBaseEntries[side];
        row.type=drop?26:24;row.displayId=200+2*uint32_t(side)+drop;row.size=1;
        row.name=drop?"Authored dropped WSG flag":"Authored WSG stand";content.objectTemplates[row.entry]=row;
    }
    for(size_t i=0;i<wowee::game::kLocalWsgGateSpawns.size();++i) {
        const auto& spawn=wowee::game::kLocalWsgGateSpawns[i];
        wowee::game::LocalObjectTemplate row;row.entry=spawn.entry;row.type=(i<4||i==6||i==7)?0:5;
        row.displayId=300+uint32_t(i);row.size=1;row.name="Authored WSG gate";content.objectTemplates[row.entry]=row;
    }
    for(size_t i=0;i<wowee::game::kLocalWsgBuffSpawns.size();++i) {
        const auto& spawn=wowee::game::kLocalWsgBuffSpawns[i];
        wowee::game::LocalObjectTemplate row;row.entry=spawn.entry;row.type=6;
        row.displayId=400+uint32_t(i);row.size=1;row.data[3]=int32_t(spawn.spell);
        row.name="Authored WSG buff trap";content.objectTemplates[row.entry]=row;
    }
    for(const auto id:wowee::game::kLocalWsgBuffSpellIds)if(!content.spell(id)) {
        wowee::game::LocalSpellDefinition buff;buff.id=id;buff.durationMs=10000;
        buff.triggeredOnly=true;buff.clientSpell=true;buff.buffSelfOnly=true;buff.buffSpeedPct=20;
        buff.name="Authored WSG buff profile";content.spells.push_back(std::move(buff));
    }
    if(!content.spell(wowee::game::kLocalWsgRecentlyDroppedSpell)) {
        wowee::game::LocalSpellDefinition recent;recent.id=wowee::game::kLocalWsgRecentlyDroppedSpell;recent.durationMs=3000;
        recent.triggeredOnly=true;recent.clientSpell=true;recent.name="Authored RecentlyDroppedFlag duration";
        content.spells.push_back(recent);
    }
    std::sort(content.spells.begin(),content.spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
}
inline std::vector<wowee::game::LocalAreaTriggerVolume> authoredWsgCaptureVolumes() {
    return {{3646,489,1540.423f,1481.325f,351.8284f,3,0,0,0,0},
            {3647,489,916.0226f,1434.405f,345.413f,3,0,0,0,0}};
}
