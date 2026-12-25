#pragma once
#include "game/local_gameplay.hpp"
#include "game/local_bags.hpp"
#include <map>

namespace wowee::game {
// P15 sWorldState (WorldState::getWorldState / setWorldState): the realm's world states - set by the ports that own them
// (npc_riggle_bassbait's Stranglethorn fishing states 197-200) and read by CONDITION_WORLD_STATE gates. WorldState::setWorldState
// writes every set to the characters database (`worldstates`: CHAR_UPD_WORLDSTATE / CHAR_INS_WORLDSTATE) and LoadWorldStates reads
// the table at startup: the realm save carries them (Save109, LocalRealm) and the revision tells it a set is not yet saved.
inline std::map<uint32_t,uint32_t>& localWorldStates(){static std::map<uint32_t,uint32_t> states;return states;}
inline uint64_t& localWorldStatesRevision(){static uint64_t revision=0;return revision;}
inline uint32_t localWorldState(uint32_t index){const auto& s=localWorldStates();const auto it=s.find(index);return it==s.end()?0u:it->second;}
inline void localSetWorldState(uint32_t index,uint32_t value){localWorldStates()[index]=value;++localWorldStatesRevision();}
inline constexpr size_t kLocalMaxSavedWorldStates=4096; // a bound for the save reader (AC's table holds a few dozen rows)
// P15 QuestApprenticeAnglerPlayerScript::OnPlayerCompleteQuest: Apprentice Angler's (8194) money at its completion, by level.
inline constexpr uint32_t kLocalApprenticeAnglerQuest=8194u;
inline uint32_t localApprenticeAnglerMoney(uint32_t level) {
    return level<=10?85u:level<=60?2300u:level<=69?9000u:level<=70?11200u:level<=79?12000u:19000u;
}
inline uint8_t localQuestChainStatus(const LocalRealmPlayer& player, uint32_t id) {
    if(std::binary_search(player.completedQuestIds.begin(),player.completedQuestIds.end(),id))
        return LocalQuestChainRewarded;
    for(const auto& quest:player.quests)if(quest.id==id) {
        if(quest.status==LocalQuestStatus::Active)return LocalQuestChainActive;
        if(quest.status==LocalQuestStatus::Complete)return LocalQuestChainComplete;
        if(quest.status==LocalQuestStatus::Rewarded)return LocalQuestChainRewarded;
        return 0; // Invalid state never satisfies an admission predicate.
    }
    return LocalQuestChainNone;
}
inline bool localQuestChainPlayerConditionSatisfied(const LocalRealmPlayer& player,
                                                    const LocalQuestChainPlayerCondition& condition) {
    if(!condition.id)return false;
    bool matched=false;
    switch(condition.kind) {
    case LocalQuestChainPlayerConditionKind::ItemCount: {
        if(!condition.value)return false;
        uint64_t count=0;
        for(const auto& stack:player.inventory)if(stack.itemId==condition.id)count+=stack.count;
        if(condition.includeBank)
            localForEachBankStack(player,[&](const LocalItemStack& stack){if(stack.itemId==condition.id)count+=stack.count;}); // 4.1006
        matched=count>=condition.value;
        break;
    }
    case LocalQuestChainPlayerConditionKind::ReputationRank:
        if(!condition.value || condition.value>255 || condition.includeBank)return false;
        matched=(condition.value&(1u<<localReputationRank(player,condition.id)))!=0;
        break;
    case LocalQuestChainPlayerConditionKind::KnownSpell:
        if(condition.value || condition.includeBank)return false;
        matched=std::find(player.knownSpells.begin(),player.knownSpells.end(),condition.id)!=player.knownSpells.end();
        break;
    case LocalQuestChainPlayerConditionKind::ZoneId: // 4.1337
        if(condition.value || condition.includeBank)return false;
        matched=player.zoneId==condition.id;
        break;
    case LocalQuestChainPlayerConditionKind::ClassMask:
        if(condition.value || condition.includeBank || player.classId<1 || player.classId>32)return false;
        matched=(condition.id&(1u<<(player.classId-1)))!=0;
        break;
    case LocalQuestChainPlayerConditionKind::SpawnMask: // P15 ConditionMgr: (1 << object->GetMap()->GetSpawnMode()) & ConditionValue1
        if(condition.value || condition.includeBank || player.mapSpawnMode>3)return false;
        matched=(condition.id&(1u<<player.mapSpawnMode))!=0;
        break;
    case LocalQuestChainPlayerConditionKind::AreaId: // P15 ConditionMgr: object->GetAreaId() == ConditionValue1
        if(condition.value || condition.includeBank)return false;
        matched=player.areaId==condition.id;
        break;
    case LocalQuestChainPlayerConditionKind::DailyQuestDone: // P15 IsDailyQuestDone: PLAYER_FIELD_DAILY_QUESTS holds the quest
        if(condition.value || condition.includeBank)return false;
        matched=std::any_of(player.timedQuestRewards.begin(),player.timedQuestRewards.end(),
                            [&](const LocalTimedQuestReward& done){return done.questId==condition.id&&done.kind==1;});
        break;
    case LocalQuestChainPlayerConditionKind::RewardedRepeatable: // P15 m_RewardedQuests of a repeatable quest
        if(condition.value || condition.includeBank)return false;
        matched=std::binary_search(player.rewardedRepeatableQuests.begin(),player.rewardedRepeatableQuests.end(),condition.id);
        break;
    case LocalQuestChainPlayerConditionKind::TimedQuestDone: // P15 the member's daily / weekly / monthly record of this period
        if(condition.value<1 || condition.value>3 || condition.includeBank)return false;
        matched=std::any_of(player.timedQuestRewards.begin(),player.timedQuestRewards.end(),
                            [&](const LocalTimedQuestReward& done){return done.questId==condition.id&&done.kind==condition.value;});
        break;
    case LocalQuestChainPlayerConditionKind::AuraEffect: // P15 Unit::HasAuraEffect: a held application of the spell (each marker
        // aura a gate names - On Patrol 51573, On Patrol Heartbeat Script 53707 - has its one effect at index 0)
        if(condition.value>2 || condition.includeBank)return false;
        matched=std::any_of(player.statAuras.begin(),player.statAuras.end(),
                            [&](const LocalStatAura& a){return a.spellId==condition.id&&a.remainingMs;});
        break;
    case LocalQuestChainPlayerConditionKind::WorldState: // P15 ConditionValue2 == sWorldState->getWorldState(ConditionValue1)
        if(condition.includeBank)return false;
        matched=localWorldState(condition.id)==condition.value;
        break;
    case LocalQuestChainPlayerConditionKind::Achievement:
        if(condition.value || condition.includeBank)return false;
        matched=std::any_of(player.achievementsEarned.begin(),player.achievementsEarned.end(),
                            [&](const LocalAchievementEarned& a){return a.achievement==condition.id;});
        break;
    default:return false;
    }
    return condition.negated?!matched:matched;
}
// P20 LAN272 the repeatable quests a chain gate's RewardedRepeatable condition names (SatisfyQuestPreviousQuest's
// IsQuestRewarded of a repeatable previous quest): the only readers of m_RewardedQuests' repeatables, so the only ones a
// guest's quest-giver markers need of them. Sorted, unique, nonzero.
inline std::vector<uint32_t> localRewardedRepeatableGateQuests(const std::map<uint32_t,LocalQuestChainGate>& gates) {
    std::vector<uint32_t> out;
    for(const auto& [id,gate]:gates)for(const auto& alternative:gate.alternatives)for(const auto& condition:alternative.player)
        if(condition.kind==LocalQuestChainPlayerConditionKind::RewardedRepeatable&&condition.id)out.push_back(condition.id);
    std::sort(out.begin(),out.end());out.erase(std::unique(out.begin(),out.end()),out.end());
    return out;
}
inline bool localQuestChainSatisfied(const LocalRealmPlayer& player,const LocalQuestDefinition& quest) {
    const auto& gate=quest.chainGate;
    if(!gate.defined)return !quest.prerequisite ||
        localQuestChainStatus(player,quest.prerequisite)==LocalQuestChainRewarded;
    if(!gate.unsupportedReason.empty() || gate.alternatives.empty() ||
        gate.alternatives.size()>kLocalQuestChainMaxAlternatives ||
        (gate.maxLevel && player.level>gate.maxLevel))return false;
    if(gate.orderedPrevious.size()>kLocalQuestChainMaxPreviousRules)return false;
    // Validate every row before deciding, including rows after the first match.
    for(const auto& rule:gate.orderedPrevious) {
        if(!rule.when.questId || !rule.when.statusMask || rule.when.statusMask>=15 ||
           rule.requirements.size()>kLocalQuestChainMaxPredicates)return false;
        for(const auto& predicate:rule.requirements)
            if(!predicate.questId || !predicate.statusMask || predicate.statusMask>=15)return false;
    }
    if(!gate.orderedPrevious.empty()) {
        bool found=false;
        for(const auto& rule:gate.orderedPrevious) {
            if(!(rule.when.statusMask&localQuestChainStatus(player,rule.when.questId)))continue;
            for(const auto& predicate:rule.requirements)
                if(!(predicate.statusMask&localQuestChainStatus(player,predicate.questId)))return false;
            found=true;break;
        }
        if(!found)return false;
    }
    for(const auto& alternative:gate.alternatives) {
        if(alternative.quests.size()>kLocalQuestChainMaxPredicates ||
            alternative.player.size()>kLocalQuestChainMaxPlayerConditions)return false;
        bool matched=true;
        for(const auto& predicate:alternative.quests) {
            if(!predicate.questId || !predicate.statusMask || predicate.statusMask>=15)return false;
            if(!(predicate.statusMask&localQuestChainStatus(player,predicate.questId)))matched=false;
        }
        for(const auto& condition:alternative.player)
            if(!localQuestChainPlayerConditionSatisfied(player,condition))matched=false;
        if(matched)return true;
    }
    return false;
}
// Shared by host acceptance, native/FrameXML dialogue, and world markers.
// Host interaction checks still own range, phase, NPC identity and skill-line
// support; this function only reads replicated character/immutable quest data.
// P15 logLimit false: Player::CanTakeQuest alone, without CanAddQuest's full log (Spell::EffectQuestComplete).
inline const char* localQuestAcceptanceError(const LocalRealmPlayer& player,const LocalQuestDefinition& quest,bool logLimit=true) {
    if(player.race<1 || player.race>32 || player.classId<1 || player.classId>32)
        return "Invalid character profile for this quest";
    if(quest.allowableRaces && !(quest.allowableRaces&(1u<<(player.race-1))))return "This quest is not offered to your race";
    if(quest.allowableClasses && !(quest.allowableClasses&(1u<<(player.classId-1))))return "This quest is not offered to your class";
    if(player.level<quest.minLevel)return "Level too low for this quest";
    if(quest.chainGate.defined && quest.chainGate.maxLevel && player.level>quest.chainGate.maxLevel)
        return "Level too high for this quest";
    // Riding (SkillLine 762) is the character's riding skill, not a profession.
    if(quest.requiredSkill==762u) {
        if(!player.ridingSkill)return "This quest requires the Riding skill";
        if(quest.requiredSkillValue&&player.ridingSkill<quest.requiredSkillValue)return "Your Riding skill is too low for this quest";
    } else {
    if(quest.requiredSkill && std::none_of(player.professions.begin(),player.professions.end(),
        [&](const auto& skill){return skill.skillId==quest.requiredSkill;}))return "This quest requires a profession skill";
    // Player::SatisfyQuestSkill: the skill value too.
    if(quest.requiredSkill && quest.requiredSkillValue && std::none_of(player.professions.begin(),player.professions.end(),
        [&](const auto& skill){return skill.skillId==quest.requiredSkill && skill.current>=quest.requiredSkillValue;}))
        return "Your profession skill is too low for this quest";
    }
    if(quest.requiredMinRepFaction && localReputationStanding(player,quest.requiredMinRepFaction)<quest.requiredMinRepValue)
        return "Your reputation is too low for this quest";
    if(quest.requiredMaxRepFaction && localReputationStanding(player,quest.requiredMaxRepFaction)>=quest.requiredMaxRepValue)
        return "Your reputation is too high for this quest";
    for(size_t i=0;i<quest.requiredReputationFactions.size();++i)
        if(quest.requiredReputationFactions[i] && localReputationStanding(player,quest.requiredReputationFactions[i])<quest.requiredReputationValues[i])
            return "Your reputation is too low for this quest";
    const auto status=localQuestChainStatus(player,quest.id);
    if(status==LocalQuestChainRewarded)return "Quest reward already claimed";
    // a pooled quest the current period does not offer.
    if(quest.poolIdle)return "That quest is not offered today";
    // npc_wg_quest_giver::OnGossipHello: the attackers' and defenders' Wintergrasp quests by the side now.
    if(quest.wgIdle)return "That quest is not offered now";
    // SatisfyQuestDay / SatisfyQuestWeek.
    if(quest.resetKind && std::any_of(player.timedQuestRewards.begin(),player.timedQuestRewards.end(),
        [&](const auto& done){return done.questId==quest.id;}))
        return quest.resetKind==1?"You have completed that quest today":quest.resetKind==2?"You have completed that quest this week":"You have completed that quest this month"; // 4.1726 monthly
    // SatisfyQuestDay: at most PLAYER_MAX_DAILY_QUESTS (25) dailies a day (INVALIDREASON_DAILY_QUESTS_REMAINING).
    if(quest.resetKind==1 && std::count_if(player.timedQuestRewards.begin(),player.timedQuestRewards.end(),
        [](const auto& done){return done.kind==1;})>=25)
        return "You have completed the maximum number of daily quests for today";
    if(status!=LocalQuestChainNone)return "Quest already accepted";
    if(logLimit && player.quests.size()>=LocalGameplay::MaxQuests)return "Active quest log is full (32); turn in or abandon a quest";
    if(!quest.chainGate.unsupportedReason.empty())return "This quest chain requires unsupported realm behavior";
    if(!localQuestChainSatisfied(player,quest))return "Quest chain requirements are not satisfied";
    return nullptr;
}
}
