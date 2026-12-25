#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_stat_auras.hpp"
#include "game/local_weapon_imbue.hpp"
#include "game/local_runeforging.hpp"
#include <optional>
namespace wowee::game {
struct LocalHumanResilienceItem {
    uint32_t id;
    std::array<int32_t,3> rating;
    bool scaling;
};
inline constexpr LocalHumanResilienceItem kLocalHumanResilienceItems[]={
#include "game/local_human_resilience_items_generated.inc"
};
inline const LocalHumanResilienceItem* localHumanResilienceItem(uint32_t id) {
    const auto found=std::lower_bound(std::begin(kLocalHumanResilienceItems),std::end(kLocalHumanResilienceItems),id,
        [](const auto& row,uint32_t wanted){return row.id<wanted;});
    return found!=std::end(kLocalHumanResilienceItems)&&found->id==id?found:nullptr;
}
// Real owned/equipped copies only, in the realm's existing deterministic copy
// order. Broken items contribute nothing. Unknown enchants/random/scaling
// modifiers must not silently become zero resilience: that importer is separate.
inline std::optional<std::array<int32_t,3>> localHumanEquipmentResilience(
        const LocalRealmPlayer& player,const LocalWorldContent& content) {
    std::array<int64_t,3> total{};
    for(size_t slot=0;slot<player.equipment.size();++slot) {
        const auto id=player.equipment[slot];if(!id)continue;
        const auto* definition=content.item(id);
        if(!definition||!localEquipmentFits(definition->inventoryType,definition->slot,slot))continue;
        uint64_t ordinal=uint64_t(std::count(player.equipment.begin(),player.equipment.begin()+slot+1,id));
        const LocalItemStack* owned=nullptr;
        for(const auto& stack:player.inventory)if(stack.itemId==id) {
            if(ordinal>stack.count)ordinal-=stack.count;
            else {owned=&stack;break;}
        }
        if(!owned)continue;
        const auto& state=owned->instance;
        if(state.maxDurability&&!state.curDurability)continue;
        // an enchantment whose effects this realm knows (local_item_enchant.hpp,
        // a weapon imbue, a rogue poison, a rune) is no unknown modifier.
        const auto known=[](uint32_t enchant){return !enchant||localItemEnchantment(enchant)||localWeaponImbueEnchant(enchant)||
                                                      localRoguePoisonEnchant(enchant)||localRuneOfEnchant(enchant);};
        // a random property or suffix whose enchantments are known and carry no resilience.
        const auto randomKnown=[&]{
            if(!state.randomPropertyId)return true;
            if(!localItemRandomRow(state.randomPropertyId))return false;
            for(const auto& r:localItemRandomEnchants(*owned)) {
                if(!r.enchant)continue;
                const auto* e=localItemEnchantment(r.enchant);
                if(!e)return false;
                for(size_t k=0;k<3;++k)if(e->type[k]==5&&e->arg[k]==35)return false;
            }
            return true;
        };
        if(!known(state.permanentEnchantId)||!known(state.temporaryEnchantId)||!randomKnown()||
           std::any_of(state.socketEnchantIds.begin(),state.socketEnchantIds.end(),[](uint32_t id){return id!=0;}))
            return std::nullopt;
        if(const auto* metadata=localHumanResilienceItem(id)) {
            if(metadata->scaling)return std::nullopt;
            for(size_t i=0;i<total.size();++i)total[i]+=metadata->rating[i];
        }
    }
    // CR_CRIT_TAKEN_MELEE / RANGED / SPELL of the timed buffs and enchantments.
    for(size_t i=0;i<total.size();++i)total[i]+=localTimedRating(player,content,unsigned(14+i));
    std::array<int32_t,3> result{};
    for(size_t i=0;i<result.size();++i)result[i]=int32_t(std::clamp<int64_t>(total[i],0,1000000));
    return result;
}
} // namespace wowee::game
