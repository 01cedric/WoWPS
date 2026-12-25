#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace wowee::game {
// Immutable acceptance predicates. Alternatives are OR; each alternative is
// AND. These are local state bits, not Trinity/AzerothCore QuestStatus values.
inline constexpr uint8_t LocalQuestChainNone = 1, LocalQuestChainActive = 2,
    LocalQuestChainComplete = 4, LocalQuestChainRewarded = 8;
inline constexpr size_t kLocalQuestChainMaxAlternatives = 16,
    kLocalQuestChainMaxPredicates = 16,
    kLocalQuestChainMaxPlayerConditions = 16,
    kLocalQuestChainMaxPreviousRules = 16;
struct LocalQuestChainPredicate {
    uint32_t questId = 0;
    uint8_t statusMask = 0;
};
enum class LocalQuestChainPlayerConditionKind : uint8_t {
    ItemCount = 1,
    ReputationRank = 2,
    KnownSpell = 3,
    ZoneId = 4,        // 4.1337 CONDITION_ZONEID: the character's zone
    ClassMask = 5,     // 4.1337 CONDITION_CLASS: the character's class in the mask
    Achievement = 6,   // 4.1337 CONDITION_ACHIEVEMENT: Player::HasAchieved
    SpawnMask = 7,     // P15 CONDITION_SPAWNMASK: the spawn mode of the character's map in the mask
    AreaId = 8,        // P15 CONDITION_AREAID (23): WorldObject::GetAreaId of the character
    DailyQuestDone = 9, // P15 CONDITION_DAILY_QUEST_DONE (43): Player::IsDailyQuestDone (today's daily rewards)
    RewardedRepeatable = 10, // P15 SatisfyQuestPreviousQuest's IsQuestRewarded of a repeatable previous quest (rewarded once)
    TimedQuestDone = 11, // P15 !SatisfyQuestDay / Week of an exclusive-group member: rewarded in this reset period (value: kind)
    AuraEffect = 12,  // P15 CONDITION_AURA (1): Unit::HasAuraEffect(spell, effect index) of the character (value: the index)
    WorldState = 13   // P15 CONDITION_WORLD_STATE (11): sWorldState->getWorldState(index) == value
};
// Player-state conditions are immutable admission metadata. `value` is the
// required item count, reputation-rank bit mask, or zero for KnownSpell.
// ItemCount alone uses includeBank; all kinds may be complemented by negated.
struct LocalQuestChainPlayerCondition {
    LocalQuestChainPlayerConditionKind kind = LocalQuestChainPlayerConditionKind::ItemCount;
    uint32_t id = 0;
    uint32_t value = 0;
    bool includeBank = false;
    bool negated = false;
};
struct LocalQuestChainAlternative {
    std::vector<LocalQuestChainPredicate> quests;
    std::vector<LocalQuestChainPlayerCondition> player;
};
// First matching predecessor decides, including an immediate rejection when
// its group requirements fail. This is not an OR of complete conjunctions.
struct LocalQuestChainPreviousRule {
    LocalQuestChainPredicate when;
    std::vector<LocalQuestChainPredicate> requirements;
};
struct LocalQuestChainGate {
    bool defined = false; // A defined gate replaces the old scalar prerequisite.
    uint8_t maxLevel = 0;
    std::vector<LocalQuestChainAlternative> alternatives;
    std::vector<LocalQuestChainPreviousRule> orderedPrevious;
    std::string unsupportedReason;
};
}
