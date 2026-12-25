#pragma once

#include "game/local_gameplay.hpp"
#include "game/local_quest_eligibility.hpp"
#include "game/quest_giver_status.hpp"
#include "game/local_quest_xp.hpp"
#include <algorithm>

namespace wowee::game {

// World markers must remain visible beyond talking range. Read only the
// authoritative quest snapshot; opening/closing a dialogue cannot change it.
inline QuestGiverStatus localQuestMarkerStatus(const LocalRealmPlayer& player,
                                               const LocalRealmNpc& npc,
                                               const std::vector<LocalQuestDefinition>& quests) {
    if (!npc.questGiver || npc.dead || npc.health == 0 || npc.aggressive ||
        npc.mapId != player.mapId || npc.instanceId != player.instanceId ||
        player.race < 1 || player.race > 32 || player.classId < 1 || player.classId > 32) {
        return QuestGiverStatus::NONE;
    }

    const auto rewarded = [&](uint32_t id) {
        return std::binary_search(player.completedQuestIds.begin(), player.completedQuestIds.end(), id);
    };
    // Player::GetQuestDialogStatus: the highest status of the NPC's quests (DIALOG_STATUS_* order).
    auto result = QuestGiverStatus::NONE;
    const auto raise = [&](QuestGiverStatus s) { if (uint8_t(s) > uint8_t(result)) result = s; };
    for (const auto& quest : quests) {
        if (rewarded(quest.id)) continue;
        const auto progress = std::find_if(player.quests.begin(), player.quests.end(),
            [&](const LocalQuestProgress& entry) { return entry.id == quest.id; });
        if (progress != player.quests.end()) {
            if (quest.turnInEntry != npc.entry) continue;
            if (progress->status == LocalQuestStatus::Complete) raise(QuestGiverStatus::REWARD);
            else if (progress->status == LocalQuestStatus::Active) raise(QuestGiverStatus::INCOMPLETE);
            continue;
        }
        if (quest.giverEntry != npc.entry) continue;
        if (localQuestAcceptanceError(player, quest)) {
            // CanSeeStartQuest: only the level is missing, and it is within Quests.HighLevelHideDiff (7).
            if (player.level < quest.minLevel && player.level + 7u >= quest.minLevel) {
                auto atLevel = player; atLevel.level = uint8_t(quest.minLevel);
                if (!localQuestAcceptanceError(atLevel, quest)) raise(QuestGiverStatus::UNAVAILABLE);
            }
            continue;
        }
        // Quests.LowLevelHideDiff (4): a quest more than four levels below the character is low level.
        const auto* xp = localQuestXp(quest.id);
        const int32_t questLevel = xp && xp->questLevel != -1 ? xp->questLevel : int32_t(player.level);
        const bool notLow = int32_t(player.level) <= questLevel + 4;
        if (!quest.repeatable && !quest.resetKind) raise(notLow ? QuestGiverStatus::AVAILABLE : QuestGiverStatus::LOW_LEVEL_AVAILABLE);
        else if (quest.resetKind == 1) raise(notLow ? QuestGiverStatus::AVAILABLE_REP : QuestGiverStatus::LOW_LEVEL_AVAILABLE_REP);
        else if (quest.resetKind) raise(notLow ? QuestGiverStatus::AVAILABLE : QuestGiverStatus::LOW_LEVEL_AVAILABLE);
        else raise(notLow ? QuestGiverStatus::REWARD_REP : QuestGiverStatus::LOW_LEVEL_REWARD_REP);
    }
    return result;
}

} // namespace wowee::game
