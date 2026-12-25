#pragma once
// Creature::SelectLevel: a level between MinLevel and MaxLevel with that level's creature_classlevelstats
// health, melee damage and armor, from generate_creature_levels.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>
namespace wowee::game {
struct LocalCreatureLevelRow { uint32_t entry, level, health, damage, armor; };
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_CREATURE_LEVELS)
extern const LocalCreatureLevelRow kLocalCreatureLevels[25100];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalCreatureLevelRow kLocalCreatureLevels[] = {
#else
inline constexpr LocalCreatureLevelRow kLocalCreatureLevels[] = {
#endif
#include "game/local_creature_levels_generated.inc"
};
static_assert(sizeof(kLocalCreatureLevels) / sizeof(kLocalCreatureLevels[0]) == 25100);
#endif
/// The creature's levels, [first, last); empty for a creature of one level.
inline std::pair<const LocalCreatureLevelRow*,const LocalCreatureLevelRow*> localCreatureLevels(uint32_t entry) {
    const auto first=std::lower_bound(std::begin(kLocalCreatureLevels),std::end(kLocalCreatureLevels),entry,
        [](const LocalCreatureLevelRow& r,uint32_t e){return r.entry<e;});
    auto last=first;while(last!=std::end(kLocalCreatureLevels)&&last->entry==entry)++last;
    return {first,last};
}
inline const LocalCreatureLevelRow* localCreatureLevel(uint32_t entry,uint32_t level) {
    const auto [first,last]=localCreatureLevels(entry);
    for(auto it=first;it!=last;++it)if(it->level==level)return it;
    return nullptr;
}
}
