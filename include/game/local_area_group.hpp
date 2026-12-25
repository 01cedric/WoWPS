#pragma once
// SpellInfo::CheckLocation's AreaGroupId arm: a spell with an AreaGroup row is
// cast and held only in the zones and areas of that row and of the rows its
// nextGroup chain names (SPELL_FAILED_INCORRECT_AREA; Player::UpdateAreaDependentAuras),
// from generate_area_groups.py.
#include "game/local_gameplay.hpp"
#include <algorithm>
#include <iterator>
namespace wowee::game {
struct LocalAreaGroup { uint32_t id, area[6], next; };
inline constexpr LocalAreaGroup kLocalAreaGroups[] = {
#include "game/local_area_groups_generated.inc"
};
inline const LocalAreaGroup* localAreaGroup(uint32_t id) {
    const auto it=std::lower_bound(std::begin(kLocalAreaGroups),std::end(kLocalAreaGroups),id,
        [](const LocalAreaGroup& g,uint32_t v){return g.id<v;});
    return it!=std::end(kLocalAreaGroups)&&it->id==id?&*it:nullptr;
}
/// 4.1178 the zone or area is one of the group chain's (0: no group, anywhere).
inline bool localAreaGroupOk(uint32_t groupId,uint32_t zoneId,uint32_t areaId) {
    // SpellInfo::AreaGroupId is an int32 checked only when > 0 (SpellInfo::CheckLocation): -1 (0xFFFFFFFF, the
    // Frostworg Denmother's 56313) is no restriction.
    if(!groupId||groupId>=0x80000000u)return true;
    const auto* g=localAreaGroup(groupId);
    for(unsigned hops=0;g&&hops<16;++hops) {
        for(const auto a:g->area)if(a&&(a==zoneId||a==areaId))return true;
        if(!g->next)break;
        g=localAreaGroup(g->next);
    }
    return false;
}
/// True when the spell has no AreaGroupId or the zone or area is one of its group chain's.
inline bool localSpellAreaGroupOk(const LocalSpellDefinition& d,uint32_t zoneId,uint32_t areaId) {
    if(!d.areaGroupId||uint32_t(d.areaGroupId)>=0x80000000u)return true; // 4.1838 int32 AreaGroupId > 0 only
    const auto* g=localAreaGroup(d.areaGroupId);
    for(unsigned hops=0;g&&hops<16;++hops) {
        for(const auto a:g->area)if(a&&(a==zoneId||a==areaId))return true;
        if(!g->next)break;
        g=localAreaGroup(g->next);
    }
    return false;
}
}
