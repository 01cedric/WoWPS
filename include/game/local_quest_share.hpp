#pragma once
// Player::CanShareQuest: QUEST_FLAGS_SHARABLE quests (generate_quest_sharable.py).
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
inline constexpr uint32_t kLocalSharableQuests[] = {
#include "game/local_quest_sharable_generated.inc"
};
inline bool localQuestSharable(uint32_t quest) {
    return std::binary_search(std::begin(kLocalSharableQuests), std::end(kLocalSharableQuests), quest);
}
}
