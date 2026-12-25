#pragma once
// the openable items (ITEM_FLAG_HAS_LOOT): item_loot_template with the
// reference_loot_template rows it reaches and the template's money range,
// from generate_item_loot.py; its LockID for 4.164.
#include "game/local_pickpocket.hpp"
namespace wowee::game {
struct LocalOpenableItem { uint32_t item=0, lock=0, minMoney=0, maxMoney=0; };
inline constexpr LocalOpenableItem kLocalOpenableItems[] = {
#define LOCAL_ITEM_LOOT_ITEMS
#include "game/local_item_loot_generated.inc"
#undef LOCAL_ITEM_LOOT_ITEMS
};
inline constexpr LocalPickpocketRow kLocalItemLootRows[] = {
#include "game/local_item_loot_generated.inc"
};
// SKILL_LOCKPICKING and the openable items' locks' Pick Lock requirement.
inline constexpr uint16_t kLocalSkillLockpicking = 633;
struct LocalItemLock { uint32_t lock=0, pickSkill=0; };
inline constexpr LocalItemLock kLocalItemLocks[] = {
#define LOCAL_ITEM_LOCKS
#include "game/local_item_loot_generated.inc"
#undef LOCAL_ITEM_LOCKS
};
inline const LocalItemLock* localItemLock(uint32_t lock) {
    for(const auto& l:kLocalItemLocks)if(l.lock==lock)return &l;
    return nullptr;
}
inline constexpr uint32_t kLocalItemFlagUnlocked = 0x4u; // ITEM_FIELD_FLAG_UNLOCKED
inline const LocalOpenableItem* localOpenableItem(uint32_t item) {
    const auto it=std::lower_bound(std::begin(kLocalOpenableItems),std::end(kLocalOpenableItems),item,
        [](const LocalOpenableItem& o,uint32_t e){return o.item<e;});
    return it!=std::end(kLocalOpenableItems)&&it->item==item?&*it:nullptr;
}
/// The item's loot rows and the references they reach, as creature loot rows.
inline std::vector<LocalGameObjectLootRow> localItemLootRows(uint32_t loot,LocalLootReferences* refs=nullptr,unsigned depth=0) {
    std::vector<LocalGameObjectLootRow> rows;
    auto it=std::lower_bound(std::begin(kLocalItemLootRows),std::end(kLocalItemLootRows),loot,
        [](const LocalPickpocketRow& r,uint32_t l){return r.loot<l;});
    for(;it!=std::end(kLocalItemLootRows)&&it->loot==loot;++it) {
        LocalGameObjectLootRow row;row.itemId=it->item;row.chance=it->chance;row.group=it->group;
        row.minCount=it->minCount;row.maxCount=it->maxCount;row.questRequired=it->quest!=0;row.reference=it->reference;
        rows.push_back(row);
    }
    if(refs&&depth<8)for(const auto& row:rows)if(row.reference&&!refs->count(row.reference))
        (*refs)[row.reference]=localItemLootRows(row.reference|0x80000000u,refs,depth+1);
    return rows;
}
}
