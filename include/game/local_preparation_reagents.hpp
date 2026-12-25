#pragma once
#include <algorithm>
#include "game/local_gameplay.hpp"

namespace wowee::game {
inline constexpr std::array<uint32_t,2> kLocalPvpPreparationSpellIds={32727,44521};
inline size_t localRemoveTemporaryPvpPreparation(LocalRealmPlayer& player) {
    return std::erase_if(player.statAuras,[](const auto& aura){
        return std::find(kLocalPvpPreparationSpellIds.begin(),kLocalPvpPreparationSpellIds.end(),aura.spellId)!=kLocalPvpPreparationSpellIds.end();
    });
}
inline bool localSourcePreparationAura(const LocalSpellDefinition& spell) {
    if(!spell.clientSpell||!spell.unsupportedReason.empty())return false;
    for(unsigned slot=0;slot<3;++slot)if((spell.effectMask&(1u<<slot))&&spell.effectAura[slot]==215) {
        switch(spell.sourceEffect[slot]) {
            case 6:case 35:case 65:case 119:case 128:case 129:case 143:return true;
            default:break;
        }
    }
    return false;
}
// Player::CanNoReagentCast / AuraEffect::HandleArenaPreparation at the
// reviewed AzerothCore pin: Attr5 requires the flag held by aura type 215.
// Derive it from live accepted aura holders, not an inactive world or a
// client-owned boolean. Removing one holder does not remove another holder.
inline bool localCanPreparationNoReagentCast(const LocalRealmPlayer& player,
                                            const LocalWorldContent& content,
                                            const LocalSpellDefinition& cast) {
    if(!cast.sourceNoReagentCostWithAura)return false;
    for(const auto& aura:player.statAuras) {
        if(!aura.remainingMs||aura.mapId!=player.mapId||aura.instanceId!=player.instanceId)continue;
        const auto it=std::lower_bound(content.spells.begin(),content.spells.end(),aura.spellId,
            [](const auto& spell,uint32_t id){return spell.id<id;});
        if(it!=content.spells.end()&&it->id==aura.spellId&&localSourcePreparationAura(*it))return true;
    }
    return false;
}
} // namespace wowee::game
