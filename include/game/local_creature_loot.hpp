#pragma once
// Creature::generateLoot: creature_loot_template of the template's lootid with the reference tables it reaches
// (4.1859 conditioned rows with their condition set, 4.1637 of the creature's loot mode), from generate_creature_loot.py; rolled by localRollCreatureLoot.
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <vector>
namespace wowee::game {
// lootMode: the row's creature_loot_template / reference_loot_template LootMode, matched against the creature's
// (LootTemplate::Process's `lootMode & i->lootmode`).
// condition: the row's conditions set (local_loot_conditions_generated.inc, 0 none) - LootItem::AllowedForPlayer.
struct LocalCreatureLootRow { uint32_t owner, itemId; float chance; uint32_t group, minCount, maxCount, questRequired, reference, lootMode, condition; };
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_CREATURE_LOOT)
extern const LocalCreatureLootRow kLocalCreatureLoot[115752];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalCreatureLootRow kLocalCreatureLoot[] = {
#else
inline constexpr LocalCreatureLootRow kLocalCreatureLoot[] = {
#endif
#include "game/local_creature_loot_generated.inc"
};
static_assert(sizeof(kLocalCreatureLoot) / sizeof(kLocalCreatureLoot[0]) == 115752);
#endif
// ConditionMgr's rows on creature_loot_template / reference_loot_template (CONDITION_SOURCE_TYPE 1 / 10), by set.
struct LocalLootConditionRow { uint32_t set, elseGroup, type, negative, value1, value2, value3; };
inline constexpr LocalLootConditionRow kLocalLootConditions[] = {
#include "game/local_loot_conditions_generated.inc"
};
/// The conditions of one set as the player-condition evaluator reads them (empty for set 0 or an unknown set).
inline std::vector<LocalGossipCondition> localLootConditions(uint32_t set) {
    std::vector<LocalGossipCondition> out;
    if(!set)return out;
    const auto* first=std::lower_bound(std::begin(kLocalLootConditions),std::end(kLocalLootConditions),set,
        [](const LocalLootConditionRow& r,uint32_t s){return r.set<s;});
    for(auto* r=first;r!=std::end(kLocalLootConditions)&&r->set==set;++r) {
        LocalGossipCondition c;c.type=uint8_t(std::min<uint32_t>(r->type,255));c.elseGroup=uint8_t(std::min<uint32_t>(r->elseGroup,255));
        c.negative=r->negative!=0;c.value1=r->value1;c.value2=r->value2;c.value3=r->value3;out.push_back(c);
    }
    return out;
}
struct LocalCreatureLootId { uint32_t entry, lootId; };
inline constexpr LocalCreatureLootId kLocalCreatureLootIds[] = {
#include "game/local_creature_loot_ids_generated.inc"
};
/// creature_template.lootid (the entry itself unless listed).
inline uint32_t localCreatureLootId(uint32_t entry) {
    const auto it=std::lower_bound(std::begin(kLocalCreatureLootIds),std::end(kLocalCreatureLootIds),entry,
        [](const LocalCreatureLootId& r,uint32_t e){return r.entry<e;});
    return it!=std::end(kLocalCreatureLootIds)&&it->entry==entry?it->lootId:entry;
}
inline std::pair<const LocalCreatureLootRow*,const LocalCreatureLootRow*> localCreatureLootRows(uint32_t owner) {
    const auto first=std::lower_bound(std::begin(kLocalCreatureLoot),std::end(kLocalCreatureLoot),owner,
        [](const LocalCreatureLootRow& r,uint32_t o){return r.owner<o;});
    auto last=first;while(last!=std::end(kLocalCreatureLoot)&&last->owner==owner)++last;
    return {first,last};
}
/// The template's table and the references it reaches, in the catalog's loot row shape; false without one.
inline bool localCreatureLoot(uint32_t entry,std::vector<LocalGameObjectLootRow>& table,
                              std::map<uint32_t,std::vector<LocalGameObjectLootRow>>& refs,uint32_t lootMode=1) {
    const auto rowOf=[](const LocalCreatureLootRow& r){
        LocalGameObjectLootRow row;row.itemId=r.itemId;row.chance=r.chance;row.group=uint8_t(r.group);
        row.minCount=uint16_t(r.minCount);row.maxCount=uint16_t(r.maxCount);row.questRequired=r.questRequired!=0;row.reference=r.reference;row.condition=r.condition;return row;};
    table.clear();refs.clear();
    const auto lootId=localCreatureLootId(entry);
    if(!lootId)return false;
    std::vector<uint32_t> pending;
    for(auto [r,end]=localCreatureLootRows(lootId);r!=end;++r){if(!(r->lootMode&lootMode))continue;table.push_back(rowOf(*r));if(r->reference)pending.push_back(r->reference);}
    for(unsigned depth=0;!pending.empty()&&depth<4096;++depth) {
        const auto ref=pending.back();pending.pop_back();
        if(refs.count(ref))continue;
        auto& rows=refs[ref];
        for(auto [r,end]=localCreatureLootRows(ref|0x80000000u);r!=end;++r){if(!(r->lootMode&lootMode))continue;rows.push_back(rowOf(*r));if(r->reference)pending.push_back(r->reference);}
    }
    return !table.empty();
}
inline bool localCreatureHasLoot(uint32_t entry) {
    const auto lootId=localCreatureLootId(entry);
    if(!lootId)return false;
    const auto [first,last]=localCreatureLootRows(lootId);
    return std::any_of(first,last,[](const LocalCreatureLootRow& r){return (r.lootMode&1u)!=0;}); // LOOT_MODE_DEFAULT rows
}
}
