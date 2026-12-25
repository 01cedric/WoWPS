#pragma once
// the creatures' skinning loot (Creature::AllLootRemovedFromCorpse, Spell::EffectSkinning):
// creature_template.skinloot with its required gathering skill and elite rank, and
// skinning_loot_template with the reference_loot_template rows it reaches, from
// generate_skinning_loot.py.
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <iterator>
namespace wowee::game {
struct LocalSkinningCreature { uint32_t entry=0, loot=0, skill=0; int elite=0; };
struct LocalSkinningRow { uint32_t loot=0, item=0; float chance=100; uint8_t group=0, minCount=1, maxCount=1; int quest=0; uint32_t reference=0; };
inline constexpr LocalSkinningCreature kLocalSkinningCreatures[] = {
#define LOCAL_SKINNING_CREATURES
#include "game/local_skinning_loot_generated.inc"
#undef LOCAL_SKINNING_CREATURES
};
inline constexpr LocalSkinningRow kLocalSkinningRows[] = {
#include "game/local_skinning_loot_generated.inc"
};
inline const LocalSkinningCreature* localSkinningCreature(uint32_t entry) {
    const auto it=std::lower_bound(std::begin(kLocalSkinningCreatures),std::end(kLocalSkinningCreatures),entry,
        [](const LocalSkinningCreature& c,uint32_t e){return c.entry<e;});
    return it!=std::end(kLocalSkinningCreatures)&&it->entry==entry?&*it:nullptr;
}
/// The loot id's rows (a reference's under its id with bit 31), as creature loot rows.
inline std::vector<LocalGameObjectLootRow> localSkinningRows(uint32_t loot) {
    std::vector<LocalGameObjectLootRow> rows;
    auto it=std::lower_bound(std::begin(kLocalSkinningRows),std::end(kLocalSkinningRows),loot,
        [](const LocalSkinningRow& r,uint32_t l){return r.loot<l;});
    for(;it!=std::end(kLocalSkinningRows)&&it->loot==loot;++it) {
        LocalGameObjectLootRow row;row.itemId=it->item;row.chance=it->chance;row.group=it->group;
        row.minCount=it->minCount;row.maxCount=it->maxCount;row.questRequired=it->quest!=0;row.reference=it->reference;
        rows.push_back(row);
    }
    return rows;
}
inline void localSkinningReferences(const std::vector<LocalGameObjectLootRow>& rows,LocalLootReferences& refs,unsigned depth=0) {
    if(depth>=8)return;
    for(const auto& row:rows)if(row.reference&&!refs.count(row.reference)) {
        refs[row.reference]=localSkinningRows(row.reference|0x80000000u);
        localSkinningReferences(refs[row.reference],refs,depth+1);
    }
}
/// Spell::CheckCast (SPELL_EFFECT_SKINNING): the skill a corpse of this level asks for.
inline int32_t localSkinningCheckValue(int32_t skillValue,int32_t targetLevel) {
    return skillValue<100?(targetLevel-10)*10:targetLevel*5;
}
/// Spell::EffectSkinning: the required value the skill-up chance is measured against.
inline uint32_t localSkinningGainBasis(uint32_t targetLevel) {
    return targetLevel<10?0u:targetLevel<20?(targetLevel-10)*10:targetLevel*5;
}
}
