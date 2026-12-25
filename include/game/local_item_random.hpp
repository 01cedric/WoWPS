#pragma once
// the items' random properties and suffixes (Item::GenerateItemRandomPropertyId,
// GetItemEnchantMod, GenerateEnchSuffixFactor, Item::SetItemRandomProperties) and the
// enchantments of their PROP_ENCHANTMENT_SLOT_0..4 Player::ApplyEnchantment applies, from
// generate_item_random_properties.py.
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <random>
namespace wowee::game {
struct LocalItemRandomItem { uint32_t item, group, suffix, suffixFactor; };
struct LocalItemRandomGroupRow { uint32_t group, ench; float chance; };
struct LocalItemRandomRow { int32_t id; uint32_t enchant[5], allocationPct[5]; };
inline constexpr LocalItemRandomItem kLocalItemRandomItems[] = {
#include "game/local_item_random_items_generated.inc"
};
inline constexpr LocalItemRandomGroupRow kLocalItemRandomGroups[] = {
#include "game/local_item_random_groups_generated.inc"
};
inline constexpr LocalItemRandomRow kLocalItemRandomRows[] = {
#include "game/local_item_random_rows_generated.inc"
};
inline const LocalItemRandomItem* localItemRandomItem(uint32_t item) {
    const auto it=std::lower_bound(std::begin(kLocalItemRandomItems),std::end(kLocalItemRandomItems),item,
        [](const LocalItemRandomItem& r,uint32_t i){return r.item<i;});
    return it!=std::end(kLocalItemRandomItems)&&it->item==item?&*it:nullptr;
}
inline const LocalItemRandomRow* localItemRandomRow(int32_t id) {
    if(!id)return nullptr;
    const auto it=std::lower_bound(std::begin(kLocalItemRandomRows),std::end(kLocalItemRandomRows),id,
        [](const LocalItemRandomRow& r,int32_t i){return r.id<i;});
    return it!=std::end(kLocalItemRandomRows)&&it->id==id?&*it:nullptr;
}
/// GetItemEnchantMod: a roll over the group's chances in table order; a group whose
/// chances sum below 100 is rolled again as irand(0, floor(sum * 100) + 1) / 100
/// (an integer division, as in the source).
template<class Rng>
inline uint32_t localItemEnchantMod(uint32_t group,Rng& rng) {
    const auto first=std::lower_bound(std::begin(kLocalItemRandomGroups),std::end(kLocalItemRandomGroups),group,
        [](const LocalItemRandomGroupRow& r,uint32_t g){return r.group<g;});
    auto last=first;while(last!=std::end(kLocalItemRandomGroups)&&last->group==group)++last;
    if(first==last)return 0;
    double roll=std::uniform_real_distribution<double>(0.0,100.0)(rng);
    float sum=0;
    for(auto it=first;it!=last;++it){sum+=it->chance;if(sum>roll)return it->ench;}
    roll=double(std::uniform_int_distribution<int32_t>(0,int32_t(std::floor(sum*100))+1)(rng)/100);
    sum=0;
    for(auto it=first;it!=last;++it){sum+=it->chance;if(sum>roll)return it->ench;}
    return 0;
}
struct LocalItemRandomRoll { int32_t id=0; uint32_t suffixFactor=0; };
/// Item::CreateItem's GenerateItemRandomPropertyId and, for a suffix, UpdateItemSuffixFactor.
template<class Rng>
inline LocalItemRandomRoll localGenerateItemRandomProperty(uint32_t item,Rng& rng) {
    const auto* r=localItemRandomItem(item);
    if(!r)return {};
    const uint32_t ench=localItemEnchantMod(r->group,rng);
    const int32_t id=r->suffix?-int32_t(ench):int32_t(ench);
    if(!ench||!localItemRandomRow(id))return {};
    return {id,r->suffix?r->suffixFactor:0u};
}
/// The item's PROP_ENCHANTMENT_SLOT_0..4 and each one's amount override: a suffix's
/// AllocationPct * suffix factor / 10000 for an effect with no amount of its own.
struct LocalItemRandomEnchant { uint32_t enchant=0; int32_t suffixAmount=0; };
inline std::array<LocalItemRandomEnchant,5> localItemRandomEnchants(const LocalItemStack& stack) {
    std::array<LocalItemRandomEnchant,5> out{};
    const auto* row=localItemRandomRow(stack.instance.randomPropertyId);
    if(!row)return out;
    for(size_t k=0;k<5;++k) {
        out[k].enchant=row->enchant[k];
        if(row->id<0)out[k].suffixAmount=int32_t(uint64_t(row->allocationPct[k])*stack.instance.suffixFactor/10000u);
    }
    return out;
}
}
