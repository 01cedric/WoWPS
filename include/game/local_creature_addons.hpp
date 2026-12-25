#pragma once
// Creature::LoadCreaturesAddon's presentation: creature_addon by spawn guid, else creature_template_addon by
// entry (mount, stand state, sheath, emote state), from generate_creature_addons.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalCreatureAddon { uint32_t key, byGuid, mount, standState, sheath, emote; };
inline constexpr LocalCreatureAddon kLocalCreatureAddons[] = {
#include "game/local_creature_addons_generated.inc"
};
inline const LocalCreatureAddon* localCreatureAddon(uint32_t spawnGuid,uint32_t entry) {
    const auto find=[](uint32_t byGuid,uint32_t key)->const LocalCreatureAddon*{
        const auto it=std::lower_bound(std::begin(kLocalCreatureAddons),std::end(kLocalCreatureAddons),std::pair{byGuid,key},
            [](const LocalCreatureAddon& r,const std::pair<uint32_t,uint32_t>& k){return r.byGuid<k.first||(r.byGuid==k.first&&r.key<k.second);});
        return it!=std::end(kLocalCreatureAddons)&&it->byGuid==byGuid&&it->key==key?&*it:nullptr;
    };
    if(spawnGuid)if(const auto* row=find(1,spawnGuid))return row;
    return find(0,entry);
}
/// The animation a UNIT_FIELD_BYTES_1 stand state holds the model in (0: none): sit, the chairs, sleep, dead, kneel.
inline uint32_t localStandStateAnimation(uint32_t standState) {
    switch(standState) {
        case 1: return 97;   // SITTING
        case 2: case 5: return 103; // SIT_CHAIR_MED
        case 3: return 100;  // SLEEP
        case 4: return 102;  // SIT_CHAIR_LOW
        case 6: return 104;  // SIT_CHAIR_HIGH
        case 7: return 6;    // DEAD
        case 8: return 115;  // KNEEL_LOOP
        default: return 0;
    }
}
}
