#pragma once
// Creature::LoadEquipment: creature_equip_template's items by creature.equipment_id (0 none, -1 a random one,
// a summon ID 1), from generate_creature_equipment.py.
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalCreatureEquipItems { uint32_t entry, id, items[3]; };
struct LocalCreatureEquipId { uint32_t key, byGuid; int32_t equipmentId; };
inline constexpr LocalCreatureEquipItems kLocalCreatureEquipItems[] = {
#define LOCAL_CREATURE_EQUIP_ITEMS
#include "game/local_creature_equipment_generated.inc"
#undef LOCAL_CREATURE_EQUIP_ITEMS
};
inline constexpr LocalCreatureEquipId kLocalCreatureEquipIds[] = {
#include "game/local_creature_equipment_generated.inc"
};
/// 4.1087 ObjectMgr::GetEquipmentInfo(entry, id) for a positive id: its three items, if the row exists.
inline bool localCreatureEquipmentById(uint32_t entry,uint32_t id,std::array<uint32_t,3>& items) {
    const auto first=std::lower_bound(std::begin(kLocalCreatureEquipItems),std::end(kLocalCreatureEquipItems),entry,
        [](const LocalCreatureEquipItems& r,uint32_t e){return r.entry<e;});
    for(auto it=first;it!=std::end(kLocalCreatureEquipItems)&&it->entry==entry;++it)
        if(it->id==id){items={it->items[0],it->items[1],it->items[2]};return true;}
    return false;
}
/// UNIT_VIRTUAL_ITEM_SLOT_ID's three items for a spawn (guid 0: a summon).
inline std::array<uint32_t,3> localCreatureEquipment(uint32_t spawnGuid,uint32_t entry) {
    const auto find=[](uint32_t byGuid,uint32_t key)->const LocalCreatureEquipId*{
        const auto it=std::lower_bound(std::begin(kLocalCreatureEquipIds),std::end(kLocalCreatureEquipIds),std::pair{byGuid,key},
            [](const LocalCreatureEquipId& r,const std::pair<uint32_t,uint32_t>& k){return r.byGuid<k.first||(r.byGuid==k.first&&r.key<k.second);});
        return it!=std::end(kLocalCreatureEquipIds)&&it->byGuid==byGuid&&it->key==key?&*it:nullptr;
    };
    int32_t id=1;
    if(spawnGuid){if(const auto* g=find(1,spawnGuid))id=g->equipmentId;else if(const auto* e=find(0,entry))id=e->equipmentId;}
    if(!id)return {};
    const auto first=std::lower_bound(std::begin(kLocalCreatureEquipItems),std::end(kLocalCreatureEquipItems),entry,
        [](const LocalCreatureEquipItems& r,uint32_t e){return r.entry<e;});
    auto last=first;while(last!=std::end(kLocalCreatureEquipItems)&&last->entry==entry)++last;
    if(first==last)return {};
    const LocalCreatureEquipItems* row=nullptr;
    if(id<0)row=first+(spawnGuid*2654435761u)%uint32_t(last-first); // ObjectMgr::GetEquipmentInfo(-1): a random one
    else for(auto it=first;it!=last;++it)if(it->id==uint32_t(id)){row=&*it;break;}
    return row?std::array<uint32_t,3>{row->items[0],row->items[1],row->items[2]}:std::array<uint32_t,3>{};
}
}
