#pragma once
// the quests' honor, arena point, talent and title rewards and TimeAllowed, from
// generate_quest_extra_rewards.py.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalQuestExtraReward { uint32_t quest, honor; float honorMultiplier; uint32_t arenaPoints, talents, titleBit, timeAllowed; };
inline constexpr LocalQuestExtraReward kLocalQuestExtraRewards[] = {
#include "game/local_quest_extra_rewards_generated.inc"
};
inline const LocalQuestExtraReward* localQuestExtraReward(uint32_t quest) {
    const auto it=std::lower_bound(std::begin(kLocalQuestExtraRewards),std::end(kLocalQuestExtraRewards),quest,
        [](const LocalQuestExtraReward& r,uint32_t q){return r.quest<q;});
    return it!=std::end(kLocalQuestExtraRewards)&&it->quest==quest?&*it:nullptr;
}
/// Player::RewardQuest's honor: RewardHonor + Acore::Honor::hk_honor_at_level(level, RewardKillHonor) (ceil(m x level x 1.55)).
inline uint32_t localQuestRewardHonor(const LocalQuestExtraReward& r,uint32_t level) {
    return r.honor+(r.honorMultiplier>0.f?uint32_t(std::ceil(r.honorMultiplier*float(level)*1.55f)):0u);
}
}
