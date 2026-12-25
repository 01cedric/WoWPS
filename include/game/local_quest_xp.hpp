#pragma once
// the quests' experience and money (Quest::XPValue, Quest::GetRewMoneyMaxLevel,
// Quest::GetRewOrReqMoney) from generate_quest_xp.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalQuestXp { uint32_t quest; int32_t questLevel; uint32_t xpDifficulty, moneyDifficulty; int32_t noMoneyFromXp; };
struct LocalQuestXpLevel { uint32_t level, exp[10], money[10]; };
inline constexpr LocalQuestXp kLocalQuestXp[] = {
#include "game/local_quest_xp_generated.inc"
};
inline constexpr LocalQuestXpLevel kLocalQuestXpLevels[] = {
#include "game/local_quest_xp_levels_generated.inc"
};
inline const LocalQuestXp* localQuestXp(uint32_t quest) {
    const auto it = std::lower_bound(std::begin(kLocalQuestXp), std::end(kLocalQuestXp), quest,
        [](const LocalQuestXp& r, uint32_t q) { return r.quest < q; });
    return it != std::end(kLocalQuestXp) && it->quest == quest ? &*it : nullptr;
}
inline const LocalQuestXpLevel* localQuestXpLevel(int32_t level) {
    return level >= 1 && level <= int32_t(std::size(kLocalQuestXpLevels)) ? &kLocalQuestXpLevels[level - 1] : nullptr;
}
/// Quest::XPValue; a quest the table lacks keeps the catalog's amount.
inline uint32_t localQuestXpValue(uint32_t quest, uint8_t playerLevel, uint32_t catalogXp) {
    const auto* q = localQuestXp(quest);
    if (!q) return catalogXp;
    const int32_t questLevel = q->questLevel == -1 ? int32_t(playerLevel) : q->questLevel;
    const auto* row = localQuestXpLevel(questLevel);
    if (!row || q->xpDifficulty >= 10) return 0;
    const int32_t diffFactor = std::clamp(2 * (questLevel - int32_t(playerLevel)) + 20, 1, 10);
    uint32_t xp = uint32_t(diffFactor) * row->exp[q->xpDifficulty] / 10u;
    if (xp <= 100) xp = 5 * ((xp + 2) / 5);
    else if (xp <= 500) xp = 10 * ((xp + 5) / 10);
    else if (xp <= 1000) xp = 25 * ((xp + 12) / 25);
    else xp = 50 * ((xp + 25) / 50);
    return xp;
}
/// Quest::GetRewMoneyMaxLevel: XPValue(80) * 6 copper unless QUEST_FLAGS_NO_MONEY_FROM_XP.
inline uint32_t localQuestMaxLevelMoney(uint32_t quest, uint32_t catalogXp) {
    const auto* q = localQuestXp(quest);
    if (q && q->noMoneyFromXp) return 0;
    return localQuestXpValue(quest, 80, catalogXp) * 6u;
}
/// Quest::GetRewOrReqMoney of a reward: quest_money_reward's Money[RewardMoneyDifficulty] at the
/// player's level in place of RewardMoney when it is set.
inline uint32_t localQuestRewardMoney(uint32_t quest, uint8_t playerLevel, uint32_t catalogMoney) {
    const auto* q = localQuestXp(quest);
    if (!q || !q->moneyDifficulty || q->moneyDifficulty >= 10 || !playerLevel) return catalogMoney;
    const auto* row = localQuestXpLevel(playerLevel);
    return row && row->money[q->moneyDifficulty] ? row->money[q->moneyDifficulty] : catalogMoney;
}
}
namespace wowee::game {
// quest_template.Flags STAY_ALIVE / PARTY_ACCEPT / FLAGS_PVP, from generate_quest_flags.py.
struct LocalQuestFlags { uint32_t quest, flags; };
inline constexpr LocalQuestFlags kLocalQuestFlags[] = {
#include "game/local_quest_flags_generated.inc"
};
inline constexpr uint32_t kLocalQuestFlagStayAlive = 0x1, kLocalQuestFlagPartyAccept = 0x2, kLocalQuestFlagPvp = 0x2000;
// QuestInfoID of the PvP (41) and raid (62, 88, 89) quests.
inline constexpr LocalQuestFlags kLocalQuestTypes[] = {
#include "game/local_quest_types_generated.inc"
};
inline uint32_t localQuestType(uint32_t quest) {
    const auto it = std::lower_bound(std::begin(kLocalQuestTypes), std::end(kLocalQuestTypes), quest,
        [](const LocalQuestFlags& r, uint32_t q) { return r.quest < q; });
    return it != std::end(kLocalQuestTypes) && it->quest == quest ? it->flags : 0;
}
/// Quest::IsAllowedInRaid at normal (10-player) difficulty: QUEST_TYPE_RAID or RAID_10 (Quests.IgnoreRaid 0).
inline bool localQuestAllowedInRaid(uint32_t quest) { const auto t = localQuestType(quest); return t == 62 || t == 88; }
inline uint32_t localQuestFlags(uint32_t quest) {
    const auto it = std::lower_bound(std::begin(kLocalQuestFlags), std::end(kLocalQuestFlags), quest,
        [](const LocalQuestFlags& r, uint32_t q) { return r.quest < q; });
    return it != std::end(kLocalQuestFlags) && it->quest == quest ? it->flags : 0;
}
}
