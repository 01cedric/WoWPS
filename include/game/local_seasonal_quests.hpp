#pragma once
// game_event_seasonal_questrelation (Player::SatisfyQuestSeasonal / ResetSeasonalQuestStatus), from
// generate_seasonal_quests.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalSeasonalQuest { uint32_t quest, event; };
inline constexpr LocalSeasonalQuest kLocalSeasonalQuests[] = {
#include "game/local_seasonal_quests_generated.inc"
};
/// The game event a seasonal quest belongs to, 0 for any other quest.
inline uint32_t localSeasonalQuestEvent(uint32_t quest) {
    const auto it = std::lower_bound(std::begin(kLocalSeasonalQuests), std::end(kLocalSeasonalQuests), quest,
        [](const LocalSeasonalQuest& r, uint32_t q) { return r.quest < q; });
    return it != std::end(kLocalSeasonalQuests) && it->quest == quest ? it->event : 0;
}
}
