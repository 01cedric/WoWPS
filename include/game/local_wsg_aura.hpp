#pragma once
#include "game/local_wsg_snapshot.hpp"
#include "game/local_wsg_spell_metadata.hpp"
#include <vector>
namespace wowee::game {
inline std::vector<LocalOwnerAuraView> localWsgAuraRows(const LocalRealmPlayer& p,
    const LocalWsgView& v,const std::array<LocalWsgSpellMetadata,5>& metadata,bool includeHidden=false) {
    std::vector<LocalOwnerAuraView> rows;
    if(p.dead||p.ghost||!p.health||!validLocalWsgView(v)||v.phase!=4||v.owner!=p.guid||
       v.map!=p.mapId||v.instance!=p.instanceId||v.positionRevision!=p.positionRevision||
       v.ownerPhaseMask!=p.phaseMask||!v.ownerAuraApplication)return rows;
    const auto append=[&](uint32_t id,uint32_t remaining=0,uint32_t duration=0) {
        const auto* source=localReviewedWsgSpellMetadata(metadata,id);
        if(!source||(source->hidden&&!includeHidden))return;
        rows.push_back({id,remaining,duration,p.guid,1,
            uint8_t((source->positive?0x18:0x88)|source->auraEffectMask|(duration?0x20:0))});
    };
    if(v.recentRemainingMs)append(42792,v.recentRemainingMs,v.recentDurationMs);
    else {
        for(size_t side=0;side<2;++side)if(v.carriers[side]==p.guid)append(side?23333:23335);
        if(v.assaultSpell)append(v.assaultSpell);
    }
    return rows;
}
}
