#pragma once
#include "game/local_wsg_spell_metadata.hpp"
// Explicit authored scoped spell facts; never Original-DBC acceptance.
inline auto authoredWsgMetadata() {
    using namespace wowee::game;
    auto rows=localEmptyWsgSpellMetadata();
    for(size_t i=0;i<rows.size();++i) {
        auto& row=rows[i];auto& d=row.definition;
        row.reviewed=true;row.positive=i<3;row.auraEffectMask=d.effectMask=1;
        d.name="Authored WSG aura";d.iconId=1;d.iconPath="Interface\\Icons\\Synthetic";
        d.indefiniteDuration=i!=2;d.durationMs=i==2?3000:0;row.effects[0]={4,0,0};
        if(i>=3) {
            row.attributes=0x04000000u;row.damageTakenSchoolMask=127;
            row.damageTakenPct=i==3?50:100;row.effects[0]={87,127,row.damageTakenPct};
        }
    }
    return rows;
}
