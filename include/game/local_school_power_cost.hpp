#pragma once
#include "game/local_preparation_reagents.hpp"
namespace wowee::game {
inline bool localSourcePreparationCostAura(const LocalSpellDefinition& d) {
    if(!d.clientSpell||!d.unsupportedReason.empty()||
       (std::find(kLocalPvpPreparationSpellIds.begin(),kLocalPvpPreparationSpellIds.end(),d.id)==kLocalPvpPreparationSpellIds.end()&&d.id!=31842&&
        !(d.itemBuffCharges&&d.itemSpell)&&!(d.itemSpell&&!d.triggeredOnly&&d.durationMs&&
          (d.preparationPowerCostFlat!=std::array<int32_t,7>{}||d.preparationPowerCostPct!=std::array<int32_t,7>{}))))return false; // 4.292 Divine Illumination; 4.1897 an item's charged flat-cost buff; P13 an on-use one (Burst of Knowledge)
    for(unsigned slot=0;slot<3;++slot)if((d.effectMask&(1u<<slot))&&d.sourceEffect[slot]==6&&
        (d.effectAura[slot]==72||d.effectAura[slot]==73))return true;
    return false;
}
inline std::pair<int64_t,int64_t> localPreparationSchoolPowerCosts(
    const LocalRealmPlayer& p,const LocalWorldContent& c,const LocalSpellDefinition& cast) {
    unsigned school=0;while(school<6&&!(cast.schoolMask&(1u<<school)))++school;
    if(!cast.schoolMask)school=0;
    std::pair<int64_t,int64_t> result{};
    for(const auto& aura:p.statAuras) {
        if(!aura.remainingMs||aura.mapId!=p.mapId||aura.instanceId!=p.instanceId)continue;
        const auto it=std::lower_bound(c.spells.begin(),c.spells.end(),aura.spellId,
            [](const auto& d,uint32_t id){return d.id<id;});
        if(it==c.spells.end()||it->id!=aura.spellId||!localSourcePreparationCostAura(*it))continue;
        const auto stacks=std::min(aura.stacks,it->maxAuraStacks);
        const float scale=1.0f+float(aura.effectModPct)/100.0f;
        result.first+=int64_t(float(it->preparationPowerCostFlat[school])*scale)*stacks;
        result.second+=int64_t(float(it->preparationPowerCostPct[school])*scale)*stacks;
    }
    return result;
}
} // namespace wowee::game
