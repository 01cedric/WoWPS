#pragma once
// the creatures' pick-pocketing loot (Player::SendLoot(LOOT_PICKPOCKETING)):
// creature_template.pickpocketloot and pickpocketing_loot_template with the
// reference_loot_template rows it reaches, from generate_pickpocket_loot.py.
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <iterator>
namespace wowee::game {
struct LocalPickpocketCreature { uint32_t entry=0, loot=0; };
struct LocalPickpocketRow { uint32_t loot=0, item=0; float chance=100; uint8_t group=0, minCount=1, maxCount=1; int quest=0; uint32_t reference=0; };
inline constexpr LocalPickpocketCreature kLocalPickpocketCreatures[] = {
#define LOCAL_PICKPOCKET_CREATURES
#include "game/local_pickpocket_loot_generated.inc"
#undef LOCAL_PICKPOCKET_CREATURES
};
inline constexpr LocalPickpocketRow kLocalPickpocketRows[] = {
#include "game/local_pickpocket_loot_generated.inc"
};
inline uint32_t localPickpocketLootId(uint32_t entry) {
    const auto it=std::lower_bound(std::begin(kLocalPickpocketCreatures),std::end(kLocalPickpocketCreatures),entry,
        [](const LocalPickpocketCreature& c,uint32_t e){return c.entry<e;});
    return it!=std::end(kLocalPickpocketCreatures)&&it->entry==entry?it->loot:0u;
}
/// The loot id's rows (a reference's under its id with bit 31), as creature loot rows.
inline std::vector<LocalGameObjectLootRow> localPickpocketRows(uint32_t loot) {
    std::vector<LocalGameObjectLootRow> rows;
    auto it=std::lower_bound(std::begin(kLocalPickpocketRows),std::end(kLocalPickpocketRows),loot,
        [](const LocalPickpocketRow& r,uint32_t l){return r.loot<l;});
    for(;it!=std::end(kLocalPickpocketRows)&&it->loot==loot;++it) {
        LocalGameObjectLootRow row;row.itemId=it->item;row.chance=it->chance;row.group=it->group;
        row.minCount=it->minCount;row.maxCount=it->maxCount;row.questRequired=it->quest!=0;row.reference=it->reference;
        rows.push_back(row);
    }
    return rows;
}
inline void localPickpocketReferences(const std::vector<LocalGameObjectLootRow>& rows,LocalLootReferences& refs,unsigned depth=0) {
    if(depth>=8)return;
    for(const auto& row:rows)if(row.reference&&!refs.count(row.reference)) {
        refs[row.reference]=localPickpocketRows(row.reference|0x80000000u);
        localPickpocketReferences(refs[row.reference],refs,depth+1);
    }
}
}
