#pragma once
// quest_poi: the map markers SMSG_QUEST_POI_QUERY_RESPONSE gives the client for a quest, from
// generate_quest_pois.py (each POI's polygon centre).
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalQuestPoi { uint32_t quest; int32_t objective; uint32_t mapId; float x, y; };
inline constexpr LocalQuestPoi kLocalQuestPois[] = {
#include "game/local_quest_pois_generated.inc"
};
/// The quest's POIs, [first, last).
inline std::pair<const LocalQuestPoi*,const LocalQuestPoi*> localQuestPois(uint32_t quest) {
    const auto first=std::lower_bound(std::begin(kLocalQuestPois),std::end(kLocalQuestPois),quest,
        [](const LocalQuestPoi& r,uint32_t q){return r.quest<q;});
    auto last=first;while(last!=std::end(kLocalQuestPois)&&last->quest==quest)++last;
    return {first,last};
}
}
