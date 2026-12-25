#include "game/client_request_packets.hpp"

#include "game/opcode_table.hpp"
#include "game/opcodes.hpp"
#include "network/packet.hpp"

// every builder below follows the AzerothCore 4e80596 handler named with it; the order and width of each
// field is checked by tools/tests/wotlk_client_packets_ac_test.cpp.

namespace wowee {
namespace game {
namespace request {

namespace {
network::Packet make(LogicalOpcode op) { return network::Packet(wireOpcode(op)); }
}

// ---- world session ----

// CMSG_AREATRIGGER - AC MiscHandler.cpp WorldSession::HandleAreaTriggerOpcode: `recv_data >> triggerId` (uint32).
network::Packet areaTrigger(uint32_t triggerId) {
    auto p = make(Opcode::CMSG_AREATRIGGER); p.writeUInt32(triggerId); return p;
}
// CMSG_CANCEL_MOUNT_AURA - AC WorldSession::HandleCancelMountAuraOpcode reads nothing.
network::Packet cancelMountAura() { return make(Opcode::CMSG_CANCEL_MOUNT_AURA); }
// CMSG_NEXT_CINEMATIC_CAMERA - AC WorldSession::HandleNextCinematicCamera reads nothing.
network::Packet nextCinematicCamera() { return make(Opcode::CMSG_NEXT_CINEMATIC_CAMERA); }
// CMSG_COMPLETE_CINEMATIC - AC WorldSession::HandleCompleteCinematic reads nothing.
network::Packet completeCinematic() { return make(Opcode::CMSG_COMPLETE_CINEMATIC); }
// CMSG_FAR_SIGHT - AC WorldSession::HandleFarSightOpcode: `recvData >> apply` (bool, one byte).
network::Packet farSight(bool apply) {
    auto p = make(Opcode::CMSG_FAR_SIGHT); p.writeUInt8(apply ? 1 : 0); return p;
}
// CMSG_HEARTH_AND_RESURRECT - AC WorldSession::HandleHearthAndResurrect reads nothing.
network::Packet hearthAndResurrect() { return make(Opcode::CMSG_HEARTH_AND_RESURRECT); }
// CMSG_INSTANCE_LOCK_RESPONSE - AC InstancePackets.cpp InstanceLockResponse::Read: `>> Accept` (uint8).
network::Packet instanceLockResponse(bool accept) {
    auto p = make(Opcode::CMSG_INSTANCE_LOCK_RESPONSE); p.writeUInt8(accept ? 1 : 0); return p;
}
// CMSG_NPC_TEXT_QUERY - AC QueryHandler.cpp WorldSession::HandleNpcTextQueryOpcode: `>> textID` then `>> guid`.
network::Packet npcTextQuery(uint32_t textId, uint64_t npcGuid) {
    auto p = make(Opcode::CMSG_NPC_TEXT_QUERY); p.writeUInt32(textId); p.writeUInt64(npcGuid); return p;
}
// CMSG_QUEST_POI_QUERY - AC WorldSession::HandleQuestPOIQuery: uint32 count (at most 25), then count x uint32 quest.
network::Packet questPoiQuery(const std::vector<uint32_t>& questIds) {
    auto p = make(Opcode::CMSG_QUEST_POI_QUERY);
    const uint32_t n = questIds.size() > 25 ? 25u : static_cast<uint32_t>(questIds.size());
    p.writeUInt32(n);
    for (uint32_t i = 0; i < n; ++i) p.writeUInt32(questIds[i]);
    return p;
}
// CMSG_READY_FOR_ACCOUNT_DATA_TIMES - AC WorldSession::HandleReadyForAccountDataTimes reads nothing.
network::Packet readyForAccountDataTimes() { return make(Opcode::CMSG_READY_FOR_ACCOUNT_DATA_TIMES); }
// CMSG_RESET_INSTANCES - AC InstancePackets ResetInstances (WorldSession::HandleResetInstancesOpcode) reads nothing.
network::Packet resetInstances() { return make(Opcode::CMSG_RESET_INSTANCES); }
// CMSG_SET_ACTIONBAR_TOGGLES - AC WorldSession::HandleSetActionBarToggles: `recv_data >> ActionBar` (uint8).
network::Packet setActionBarToggles(uint8_t mask) {
    auto p = make(Opcode::CMSG_SET_ACTIONBAR_TOGGLES); p.writeUInt8(mask); return p;
}
// CMSG_WORLD_STATE_UI_TIMER_UPDATE - AC WorldSession::HandleWorldStateUITimerUpdate reads nothing.
network::Packet worldStateUiTimerUpdate() { return make(Opcode::CMSG_WORLD_STATE_UI_TIMER_UPDATE); }
// CMSG_ZONEUPDATE - AC WorldSession::HandleZoneUpdateOpcode: `recv_data >> newZone` (uint32).
network::Packet zoneUpdate(uint32_t zoneId) {
    auto p = make(Opcode::CMSG_ZONEUPDATE); p.writeUInt32(zoneId); return p;
}
// MSG_CORPSE_QUERY - AC QueryHandler.cpp WorldSession::HandleCorpseQueryOpcode reads nothing from the client.
network::Packet corpseQuery() { return make(Opcode::MSG_CORPSE_QUERY); }
// MSG_SET_DUNGEON_DIFFICULTY - AC InstancePackets.cpp SetDungeonDifficultyClient::Read: `>> Mode` (uint32).
network::Packet setDungeonDifficulty(uint32_t mode) {
    auto p = make(Opcode::MSG_SET_DUNGEON_DIFFICULTY); p.writeUInt32(mode); return p;
}
// MSG_SET_RAID_DIFFICULTY - AC InstancePackets.cpp SetRaidDifficultyClient::Read: `>> Mode` (uint32).
network::Packet setRaidDifficulty(uint32_t mode) {
    auto p = make(Opcode::MSG_SET_RAID_DIFFICULTY); p.writeUInt32(mode); return p;
}

// ---- PvP and arena ----

// CMSG_ARENA_TEAM_ACCEPT - AC ArenaTeamHandler.cpp WorldSession::HandleArenaTeamAcceptOpcode reads nothing.
network::Packet arenaTeamAccept() { return make(Opcode::CMSG_ARENA_TEAM_ACCEPT); }
// CMSG_ARENA_TEAM_DECLINE - AC WorldSession::HandleArenaTeamDeclineOpcode reads nothing.
network::Packet arenaTeamDecline() { return make(Opcode::CMSG_ARENA_TEAM_DECLINE); }
// CMSG_ARENA_TEAM_INVITE - AC WorldSession::HandleArenaTeamInviteOpcode: `recvData >> arenaTeamId >> invitedName`.
network::Packet arenaTeamInvite(uint32_t teamId, const std::string& name) {
    auto p = make(Opcode::CMSG_ARENA_TEAM_INVITE); p.writeUInt32(teamId); p.writeString(name); return p;
}
// CMSG_ARENA_TEAM_LEAVE - AC WorldSession::HandleArenaTeamLeaveOpcode: `recvData >> arenaTeamId`.
network::Packet arenaTeamLeave(uint32_t teamId) {
    auto p = make(Opcode::CMSG_ARENA_TEAM_LEAVE); p.writeUInt32(teamId); return p;
}
// CMSG_ARENA_TEAM_REMOVE - AC WorldSession::HandleArenaTeamRemoveOpcode: `>> arenaTeamId` then `>> name`.
network::Packet arenaTeamRemove(uint32_t teamId, const std::string& name) {
    auto p = make(Opcode::CMSG_ARENA_TEAM_REMOVE); p.writeUInt32(teamId); p.writeString(name); return p;
}
// CMSG_ARENA_TEAM_LEADER - AC WorldSession::HandleArenaTeamLeaderOpcode: `>> arenaTeamId` then `>> name`.
network::Packet arenaTeamLeader(uint32_t teamId, const std::string& name) {
    auto p = make(Opcode::CMSG_ARENA_TEAM_LEADER); p.writeUInt32(teamId); p.writeString(name); return p;
}
// CMSG_ARENA_TEAM_DISBAND - AC WorldSession::HandleArenaTeamDisbandOpcode: `recvData >> arenaTeamId`.
network::Packet arenaTeamDisband(uint32_t teamId) {
    auto p = make(Opcode::CMSG_ARENA_TEAM_DISBAND); p.writeUInt32(teamId); return p;
}
// CMSG_ARENA_TEAM_ROSTER - AC WorldSession::HandleArenaTeamRosterOpcode: `recvData >> arenaTeamId`.
network::Packet arenaTeamRoster(uint32_t teamId) {
    auto p = make(Opcode::CMSG_ARENA_TEAM_ROSTER); p.writeUInt32(teamId); return p;
}
// CMSG_BATTLEFIELD_PORT - AC BattleGroundHandler.cpp WorldSession::HandleBattleFieldPortOpcode:
// `recvData >> arenaType >> unk2 >> bgTypeId_ >> unk >> action` (uint8, uint8, uint32, uint16, uint8).
network::Packet battlefieldPort(uint8_t arenaType, uint32_t bgTypeId, bool enter) {
    auto p = make(Opcode::CMSG_BATTLEFIELD_PORT);
    p.writeUInt8(arenaType); p.writeUInt8(0); p.writeUInt32(bgTypeId); p.writeUInt16(0); p.writeUInt8(enter ? 1 : 0);
    return p;
}
// CMSG_BATTLEMASTER_JOIN - AC WorldSession::HandleBattlemasterJoinOpcode: guid, bgTypeId_, instanceId, joinAsGroup.
network::Packet battlemasterJoin(uint64_t battlemasterGuid, uint32_t bgTypeId, uint32_t instanceId, bool asGroup) {
    auto p = make(Opcode::CMSG_BATTLEMASTER_JOIN);
    p.writeUInt64(battlemasterGuid); p.writeUInt32(bgTypeId); p.writeUInt32(instanceId); p.writeUInt8(asGroup ? 1 : 0);
    return p;
}
// CMSG_BATTLEFIELD_LIST - AC WorldSession::HandleBattlefieldListOpcode: uint32 bgTypeId, uint8 fromWhere,
// uint8 canGainXP (the two bytes are WotLK's; Classic and TBC read the type id alone).
network::Packet battlefieldList(uint32_t bgTypeId, bool wotlkTrailer) {
    auto p = make(Opcode::CMSG_BATTLEFIELD_LIST);
    p.writeUInt32(bgTypeId);
    // fromWhere 1: AC's own comment names its two senders - "0 - battlemaster (lua: ShowBattlefieldList), 1 - UI
    // (lua: RequestBattlegroundInstanceInfo)" (BattleGroundHandler.cpp:376) - and the UI's instance list is this
    // builder's only caller (a battlemaster is greeted with CMSG_BATTLEMASTER_HELLO); then canGainXP.
    if (wotlkTrailer) { p.writeUInt8(1); p.writeUInt8(1); }
    return p;
}
// CMSG_REPORT_PVP_AFK - AC WorldSession::HandleReportPvPAFK: `recvData >> playerGuid`.
network::Packet reportPvpAfk(uint64_t playerGuid) {
    auto p = make(Opcode::CMSG_REPORT_PVP_AFK); p.writeUInt64(playerGuid); return p;
}
// CMSG_LEAVE_BATTLEFIELD - AC WorldSession::HandleBattlefieldLeaveOpcode skips uint8 unk1, uint8 unk2,
// uint32 BattlegroundTypeId, uint16 unk3 before LeaveBattleground. Before 4.1892 the client sent an empty packet:
// the first read_skip ran past the end, AC dropped the packet and the player never left the battleground.
network::Packet leaveBattlefield(uint32_t bgTypeId) {
    auto p = make(Opcode::CMSG_LEAVE_BATTLEFIELD);
    p.writeUInt8(0); p.writeUInt8(0); p.writeUInt32(bgTypeId); p.writeUInt16(0);
    return p;
}
// MSG_PVP_LOG_DATA - AC WorldSession::HandlePVPLogDataOpcode reads nothing from the client.
network::Packet pvpLogDataRequest() { return make(Opcode::MSG_PVP_LOG_DATA); }
// CMSG_BATTLEMASTER_JOIN_ARENA - AC WorldSession::HandleBattlemasterJoinArena: `>> guid >> arenaslot >> asGroup
// >> isRated` (uint64, uint8, uint8, uint8).
network::Packet battlemasterJoinArena(uint64_t battlemasterGuid, uint8_t arenaSlot, bool asGroup, bool rated) {
    auto p = make(Opcode::CMSG_BATTLEMASTER_JOIN_ARENA);
    p.writeUInt64(battlemasterGuid); p.writeUInt8(arenaSlot); p.writeUInt8(asGroup ? 1 : 0); p.writeUInt8(rated ? 1 : 0);
    return p;
}
// CMSG_BATTLEFIELD_MGR_QUEUE_INVITE_RESPONSE - AC BattlefieldHandler.cpp WorldSession::HandleBfQueueInviteResponse:
// `recvData >> battleId >> accepted` (uint32, uint8).
network::Packet battlefieldMgrQueueInviteResponse(uint32_t battleId, bool accept) {
    auto p = make(Opcode::CMSG_BATTLEFIELD_MGR_QUEUE_INVITE_RESPONSE); p.writeUInt32(battleId); p.writeUInt8(accept ? 1 : 0);
    return p;
}
// CMSG_BATTLEFIELD_MGR_ENTRY_INVITE_RESPONSE - AC WorldSession::HandleBfEntryInviteResponse: uint32 battleId, uint8.
network::Packet battlefieldMgrEntryInviteResponse(uint32_t battleId, bool accept) {
    auto p = make(Opcode::CMSG_BATTLEFIELD_MGR_ENTRY_INVITE_RESPONSE); p.writeUInt32(battleId); p.writeUInt8(accept ? 1 : 0);
    return p;
}
// CMSG_BATTLEFIELD_MGR_EXIT_REQUEST - AC WorldSession::HandleBfExitRequest: `recvData >> battleId` (uint32).
network::Packet battlefieldMgrExitRequest(uint32_t battleId) {
    auto p = make(Opcode::CMSG_BATTLEFIELD_MGR_EXIT_REQUEST); p.writeUInt32(battleId); return p;
}

// ---- quests, gossip, NPC services ----

// CMSG_QUESTGIVER_STATUS_QUERY - AC QuestHandler.cpp WorldSession::HandleQuestgiverStatusQueryOpcode: `>> guid`.
network::Packet questgiverStatusQuery(uint64_t npcGuid) {
    auto p = make(Opcode::CMSG_QUESTGIVER_STATUS_QUERY); p.writeUInt64(npcGuid); return p;
}
// CMSG_QUESTGIVER_STATUS_MULTIPLE_QUERY - AC WorldSession::HandleQuestgiverStatusMultipleQuery reads nothing.
network::Packet questgiverStatusMultipleQuery() { return make(Opcode::CMSG_QUESTGIVER_STATUS_MULTIPLE_QUERY); }
// CMSG_QUEST_QUERY - AC WorldSession::HandleQuestQueryOpcode: `recvData >> questId` (uint32).
network::Packet questQuery(uint32_t questId) {
    auto p = make(Opcode::CMSG_QUEST_QUERY); p.writeUInt32(questId); return p;
}
// CMSG_QUESTLOG_REMOVE_QUEST - AC QuestPackets.cpp QuestLogRemoveQuest::Read: `>> Slot` (uint8).
network::Packet questLogRemoveQuest(uint8_t slot) {
    auto p = make(Opcode::CMSG_QUESTLOG_REMOVE_QUEST); p.writeUInt8(slot); return p;
}
// CMSG_QUESTLOG_SWAP_QUEST - AC QuestPackets.cpp QuestLogSwapQuest::Read: `>> Slot1` then `>> Slot2` (uint8 each).
network::Packet questLogSwapQuest(uint8_t slot1, uint8_t slot2) {
    auto p = make(Opcode::CMSG_QUESTLOG_SWAP_QUEST); p.writeUInt8(slot1); p.writeUInt8(slot2); return p;
}
// CMSG_QUEST_CONFIRM_ACCEPT - AC QuestPackets.cpp QuestConfirmAcceptClient::Read: `>> QuestId` (uint32).
network::Packet questConfirmAccept(uint32_t questId) {
    auto p = make(Opcode::CMSG_QUEST_CONFIRM_ACCEPT); p.writeUInt32(questId); return p;
}
// CMSG_PUSHQUESTTOPARTY - AC QuestPackets.cpp PushQuestToParty::Read: `>> QuestId` (uint32).
network::Packet pushQuestToParty(uint32_t questId) {
    auto p = make(Opcode::CMSG_PUSHQUESTTOPARTY); p.writeUInt32(questId); return p;
}
// CMSG_QUERY_QUESTS_COMPLETED - AC WorldSession::HandleQueryQuestsCompleted reads nothing.
network::Packet queryQuestsCompleted() { return make(Opcode::CMSG_QUERY_QUESTS_COMPLETED); }
// CMSG_REPAIR_ITEM - AC NPCHandler.cpp WorldSession::HandleRepairItemOpcode: `>> npcGUID >> itemGUID >> guildBank`
// (uint64, uint64, uint8; the byte is new in 2.3.2, so Classic-like tables leave it off).
network::Packet repairItem(uint64_t vendorGuid, uint64_t itemGuid, bool guildBank, bool withGuildBankByte) {
    auto p = make(Opcode::CMSG_REPAIR_ITEM);
    p.writeUInt64(vendorGuid); p.writeUInt64(itemGuid);
    if (withGuildBankByte) p.writeUInt8(guildBank ? 1 : 0);
    return p;
}
// CMSG_STABLE_SWAP_PET - AC WorldSession::HandleStableSwapPet: `recvData >> npcGUID >> petId` (uint64, uint32).
network::Packet stableSwapPet(uint64_t npcGuid, uint32_t petNumber) {
    auto p = make(Opcode::CMSG_STABLE_SWAP_PET); p.writeUInt64(npcGuid); p.writeUInt32(petNumber); return p;
}
// CMSG_BUY_STABLE_SLOT - AC WorldSession::HandleBuyStableSlot: `recvData >> npcGUID`.
network::Packet buyStableSlot(uint64_t npcGuid) {
    auto p = make(Opcode::CMSG_BUY_STABLE_SLOT); p.writeUInt64(npcGuid); return p;
}

// ---- character ----

// CMSG_CHAR_DELETE - AC CharacterHandler.cpp WorldSession::HandleCharDeleteOpcode: `recvData >> guid` (uint64).
network::Packet charDelete(uint64_t characterGuid) {
    auto p = make(Opcode::CMSG_CHAR_DELETE); p.writeUInt64(characterGuid); return p;
}
// CMSG_EQUIPMENT_SET_USE - AC WorldSession::HandleEquipmentSetUse: EQUIPMENT_SLOT_END (19) x { packed item guid,
// uint8 srcbag, uint8 srcslot }.
network::Packet equipmentSetUse(const std::array<EquipmentSetUseSlot, 19>& slots) {
    auto p = make(Opcode::CMSG_EQUIPMENT_SET_USE);
    for (const auto& s : slots) { p.writePackedGuid(s.itemGuid); p.writeUInt8(s.srcBag); p.writeUInt8(s.srcSlot); }
    return p;
}
// CMSG_EQUIPMENT_SET_SAVE - AC WorldSession::HandleEquipmentSetSave: readPackGUID setGuid, uint32 index,
// string name, string iconName, then 19 x packed item guid.
network::Packet equipmentSetSave(uint64_t setGuid, uint32_t index, const std::string& name,
                                 const std::string& iconName, const std::array<uint64_t, 19>& itemGuids) {
    auto p = make(Opcode::CMSG_EQUIPMENT_SET_SAVE);
    p.writePackedGuid(setGuid); p.writeUInt32(index); p.writeString(name); p.writeString(iconName);
    for (uint64_t g : itemGuids) p.writePackedGuid(g);
    return p;
}
// CMSG_DELETEEQUIPMENT_SET - AC WorldSession::HandleEquipmentSetDelete: readPackGUID setGuid.
network::Packet equipmentSetDelete(uint64_t setGuid) {
    auto p = make(Opcode::CMSG_DELETEEQUIPMENT_SET); p.writePackedGuid(setGuid); return p;
}
// CMSG_REMOVE_GLYPH - AC WorldSession::HandleRemoveGlyph: `recvData >> slot` (uint32).
network::Packet removeGlyph(uint32_t slot) {
    auto p = make(Opcode::CMSG_REMOVE_GLYPH); p.writeUInt32(slot); return p;
}
// CMSG_SET_FACTION_ATWAR - AC WorldSession::HandleSetFactionAtWar: uint32 repListID, uint8 flag.
network::Packet setFactionAtWar(uint32_t repListId, bool atWar) {
    auto p = make(Opcode::CMSG_SET_FACTION_ATWAR); p.writeUInt32(repListId); p.writeUInt8(atWar ? 1 : 0); return p;
}
// CMSG_SET_FACTION_INACTIVE - AC WorldSession::HandleSetFactionInactiveOpcode: uint32 replistid, uint8 inactive.
network::Packet setFactionInactive(uint32_t repListId, bool inactive) {
    auto p = make(Opcode::CMSG_SET_FACTION_INACTIVE); p.writeUInt32(repListId); p.writeUInt8(inactive ? 1 : 0); return p;
}
// CMSG_SET_WATCHED_FACTION - AC WorldSession::HandleSetWatchedFactionOpcode: `recvData >> fact` (uint32; -1 unwatches).
network::Packet setWatchedFaction(int32_t repListId) {
    auto p = make(Opcode::CMSG_SET_WATCHED_FACTION); p.writeUInt32(static_cast<uint32_t>(repListId)); return p;
}
// CMSG_TUTORIAL_FLAG - AC WorldSession::HandleTutorialFlag: `recvData >> data` (uint32 flag index).
network::Packet tutorialFlag(uint32_t flag) {
    auto p = make(Opcode::CMSG_TUTORIAL_FLAG); p.writeUInt32(flag); return p;
}
// CMSG_TUTORIAL_RESET - AC WorldSession::HandleTutorialReset reads nothing.
network::Packet tutorialReset() { return make(Opcode::CMSG_TUTORIAL_RESET); }
// CMSG_TUTORIAL_CLEAR - AC WorldSession::HandleTutorialClear reads nothing; every tutorial word set to 0xFFFFFFFF (seen).
network::Packet tutorialClear() { return make(Opcode::CMSG_TUTORIAL_CLEAR); }
// CMSG_BATTLEFIELD_STATUS - AC WorldSession::HandleBattlefieldStatusOpcode reads nothing ("requested at login and on
// map change"): the status of the battleground the player is in and of every queue slot.
network::Packet battlefieldStatus() { return make(Opcode::CMSG_BATTLEFIELD_STATUS); }
// CMSG_LFG_GET_STATUS - AC WorldSession::HandleLfgGetStatus reads nothing; answers SMSG_LFG_UPDATE_PLAYER / _PARTY.
network::Packet lfgGetStatus() { return make(Opcode::CMSG_LFG_GET_STATUS); }
// CMSG_REQUEST_PET_INFO - AC WorldPackets::Pet::RequestPetInfo::Read reads nothing; HandleRequestPetInfo resends the
// pet's (or possessed / vehicle) spell bar (SMSG_PET_SPELLS).
network::Packet requestPetInfo() { return make(Opcode::CMSG_REQUEST_PET_INFO); }
// CMSG_ARENA_TEAM_QUERY - AC WorldSession::HandleArenaTeamQueryOpcode: `recvData >> arenaTeamId` (uint32); answers
// SMSG_ARENA_TEAM_QUERY_RESPONSE and SMSG_ARENA_TEAM_STATS.
network::Packet arenaTeamQuery(uint32_t teamId) {
    auto p = make(Opcode::CMSG_ARENA_TEAM_QUERY); p.writeUInt32(teamId); return p;
}
// CMSG_GET_CHANNEL_MEMBER_COUNT - AC WorldSession::HandleGetChannelMemberCount: `recvPacket >> channelName` (cstring);
// answers SMSG_CHANNEL_MEMBER_COUNT.
network::Packet getChannelMemberCount(const std::string& channel) {
    auto p = make(Opcode::CMSG_GET_CHANNEL_MEMBER_COUNT); p.writeString(channel); return p;
}
// CMSG_SET_TAXI_BENCHMARK_MODE - AC WorldSession::HandleSetTaxiBenchmarkOpcode: `recv_data >> mode` (uint8), the
// client's "/timetest" command (PLAYER_FLAGS_TAXI_BENCHMARK).
// CMSG_CORPSE_MAP_POSITION_QUERY - AC QueryPackets.cpp WorldPackets::Query::CorpseMapPositionQuery::Read: `>> unk`
// (uint32; the client sends the corpse's map). HandleCorpseMapPositionQuery answers four floats, all 0 in AC.
network::Packet corpseMapPositionQuery(uint32_t corpseMapId) {
    auto p = make(Opcode::CMSG_CORPSE_MAP_POSITION_QUERY); p.writeUInt32(corpseMapId); return p;
}
// CMSG_ITEM_NAME_QUERY - AC WorldSession::HandleItemNameQueryOpcode: `recvData >> itemid` (uint32), then
// read_skip<uint64> (the guid); answered from item_set_names (an item-set piece's name) by
// SMSG_ITEM_NAME_QUERY_RESPONSE.
network::Packet itemNameQuery(uint32_t itemId, uint64_t guid) {
    auto p = make(Opcode::CMSG_ITEM_NAME_QUERY); p.writeUInt32(itemId); p.writeUInt64(guid); return p;
}
network::Packet setTaxiBenchmarkMode(bool on) {
    auto p = make(Opcode::CMSG_SET_TAXI_BENCHMARK_MODE); p.writeUInt8(on ? 1 : 0); return p;
}

// ---- combat, spells, pets ----
// CMSG_CANCEL_AUTO_REPEAT_SPELL - AC WorldSession::HandleCancelAutoRepeatSpellOpcode reads nothing.
network::Packet cancelAutoRepeatSpell() { return make(Opcode::CMSG_CANCEL_AUTO_REPEAT_SPELL); }
// CMSG_GAMEOBJ_REPORT_USE - AC WorldSession::HandleGameobjectReportUse: `recvPacket >> guid` (uint64).
network::Packet gameobjReportUse(uint64_t goGuid) {
    auto p = make(Opcode::CMSG_GAMEOBJ_REPORT_USE); p.writeUInt64(goGuid); return p;
}
// CMSG_LEARN_PREVIEW_TALENTS_PET - AC WorldSession::HandleLearnPreviewTalentsPet: guid, uint32 count,
// count x (uint32 talentId, uint32 talentRank).
network::Packet learnPreviewTalentsPet(uint64_t petGuid, const std::vector<std::pair<uint32_t, uint32_t>>& talentRanks) {
    auto p = make(Opcode::CMSG_LEARN_PREVIEW_TALENTS_PET);
    p.writeUInt64(petGuid);
    p.writeUInt32(static_cast<uint32_t>(talentRanks.size()));
    for (const auto& [talent, rank] : talentRanks) { p.writeUInt32(talent); p.writeUInt32(rank); }
    return p;
}
// CMSG_LEARN_PREVIEW_TALENTS - AC WorldSession::HandleLearnPreviewTalents: uint32 count, count x (uint32
// talentId, uint32 talentRank) - each talent's final rank, counted from 0 (Player::LearnTalent spends the difference).
network::Packet learnPreviewTalents(const std::vector<std::pair<uint32_t, uint32_t>>& talentRanks) {
    auto p = make(Opcode::CMSG_LEARN_PREVIEW_TALENTS);
    p.writeUInt32(static_cast<uint32_t>(talentRanks.size()));
    for (const auto& [talent, rank] : talentRanks) { p.writeUInt32(talent); p.writeUInt32(rank); }
    return p;
}
// CMSG_GET_MIRRORIMAGE_DATA - AC WorldSession::HandleMirrorImageDataRequest: `recvData >> guid` (uint64 image).
network::Packet getMirrorImageData(uint64_t imageGuid) {
    auto p = make(Opcode::CMSG_GET_MIRRORIMAGE_DATA); p.writeUInt64(imageGuid); return p;
}
// CMSG_PET_ABANDON - AC WorldSession::HandlePetAbandon: `recvData >> guid` (uint64 pet).
network::Packet petAbandon(uint64_t petGuid) {
    auto p = make(Opcode::CMSG_PET_ABANDON); p.writeUInt64(petGuid); return p;
}
// CMSG_PET_LEARN_TALENT - AC WorldSession::HandlePetLearnTalent: guid, uint32 talentId, uint32 requestedRank.
network::Packet petLearnTalent(uint64_t petGuid, uint32_t talentId, uint32_t rank0) {
    auto p = make(Opcode::CMSG_PET_LEARN_TALENT); p.writeUInt64(petGuid); p.writeUInt32(talentId); p.writeUInt32(rank0); return p;
}
// CMSG_PET_NAME_QUERY - AC WorldSession::HandlePetNameQuery: `recvData >> petnumber` (uint32) `>> petguid` (uint64).
network::Packet petNameQuery(uint32_t petNumber, uint64_t petGuid) {
    auto p = make(Opcode::CMSG_PET_NAME_QUERY); p.writeUInt32(petNumber); p.writeUInt64(petGuid); return p;
}
// CMSG_PET_SPELL_AUTOCAST - AC WorldPackets::Pet::PetSpellAutocast::Read: PetGUID, uint32 SpellID, bool AutocastEnabled.
network::Packet petSpellAutocast(uint64_t petGuid, uint32_t spellId, bool enabled) {
    auto p = make(Opcode::CMSG_PET_SPELL_AUTOCAST); p.writeUInt64(petGuid); p.writeUInt32(spellId); p.writeUInt8(enabled ? 1 : 0); return p;
}
// CMSG_PET_STOP_ATTACK - AC WorldPackets::Pet::PetStopAttack::Read: PetGUID (uint64).
network::Packet petStopAttack(uint64_t petGuid) {
    auto p = make(Opcode::CMSG_PET_STOP_ATTACK); p.writeUInt64(petGuid); return p;
}
// CMSG_SELF_RES - AC WorldSession::HandleSelfResOpcode reads nothing.
network::Packet selfRes() { return make(Opcode::CMSG_SELF_RES); }
// CMSG_SET_SHEATHED - AC WorldPackets::Combat::SetSheathed::Read: uint32 CurrentSheathState.
network::Packet setSheathed(uint32_t sheathState) {
    auto p = make(Opcode::CMSG_SET_SHEATHED); p.writeUInt32(sheathState); return p;
}
// CMSG_UNLEARN_SKILL - AC WorldSession::HandleUnlearnSkillOpcode: `recvData >> skillId` (uint32).
network::Packet unlearnSkill(uint32_t skillId) {
    auto p = make(Opcode::CMSG_UNLEARN_SKILL); p.writeUInt32(skillId); return p;
}

// ---- groups, loot, dungeon finder ----
// CMSG_GROUP_ASSISTANT_LEADER - AC WorldSession::HandleGroupAssistantLeaderOpcode: ObjectGuid guid, bool apply.
network::Packet groupAssistantLeader(uint64_t memberGuid, bool apply) {
    auto p = make(Opcode::CMSG_GROUP_ASSISTANT_LEADER); p.writeUInt64(memberGuid); p.writeUInt8(apply ? 1 : 0); return p;
}
// CMSG_GROUP_CHANGE_SUB_GROUP - AC WorldSession::HandleGroupChangeSubGroupOpcode: std::string name, uint8 groupNr.
network::Packet groupChangeSubGroup(const std::string& name, uint8_t group0) {
    auto p = make(Opcode::CMSG_GROUP_CHANGE_SUB_GROUP); p.writeString(name); p.writeUInt8(group0); return p;
}
// CMSG_GROUP_SWAP_SUB_GROUP - AC WorldSession::HandleGroupSwapSubGroupOpcode: playerName1, playerName2.
network::Packet groupSwapSubGroup(const std::string& first, const std::string& second) {
    auto p = make(Opcode::CMSG_GROUP_SWAP_SUB_GROUP); p.writeString(first); p.writeString(second); return p;
}
// CMSG_GROUP_UNINVITE_GUID - AC WorldSession::HandleGroupUninviteGuidOpcode: ObjectGuid guid, std::string reason.
network::Packet groupUninviteGuid(uint64_t memberGuid, const std::string& reason) {
    auto p = make(Opcode::CMSG_GROUP_UNINVITE_GUID); p.writeUInt64(memberGuid); p.writeString(reason); return p;
}
// MSG_PARTY_ASSIGNMENT - AC WorldSession::HandlePartyAssignmentOpcode: uint8 assignment, bool apply, ObjectGuid guid.
network::Packet partyAssignment(uint8_t assignment, bool apply, uint64_t memberGuid) {
    auto p = make(Opcode::MSG_PARTY_ASSIGNMENT); p.writeUInt8(assignment); p.writeUInt8(apply ? 1 : 0); p.writeUInt64(memberGuid); return p;
}
// CMSG_LOOT_ROLL - AC WorldSession::HandleLootRoll: ObjectGuid guid, uint32 itemSlot, uint8 rollType.
network::Packet lootRoll(uint64_t itemGuid, uint32_t slot, uint8_t rollType) {
    auto p = make(Opcode::CMSG_LOOT_ROLL); p.writeUInt64(itemGuid); p.writeUInt32(slot); p.writeUInt8(rollType); return p;
}
// CMSG_OPT_OUT_OF_LOOT - AC WorldSession::HandleOptOutOfLootOpcode: uint32 passOnLoot.
network::Packet optOutOfLoot(bool optOut) {
    auto p = make(Opcode::CMSG_OPT_OUT_OF_LOOT); p.writeUInt32(optOut ? 1u : 0u); return p;
}
// CMSG_LFD_PLAYER_LOCK_INFO_REQUEST - AC WorldSession::HandleLfgPlayerLockInfoRequestOpcode reads nothing.
network::Packet lfdPlayerLockInfoRequest() { return make(Opcode::CMSG_LFD_PLAYER_LOCK_INFO_REQUEST); }
// CMSG_LFD_PARTY_LOCK_INFO_REQUEST - AC WorldSession::HandleLfgPartyLockInfoRequestOpcode reads nothing.
network::Packet lfdPartyLockInfoRequest() { return make(Opcode::CMSG_LFD_PARTY_LOCK_INFO_REQUEST); }
// CMSG_LFG_LEAVE - AC WorldPackets::LFG::LFGLeave::Read() is empty: the packet has no body.
network::Packet lfgLeave() { return make(Opcode::CMSG_LFG_LEAVE); }
// CMSG_LFG_PROPOSAL_RESULT - AC WorldSession::HandleLfgProposalResultOpcode: uint32 proposalID, bool accept.
network::Packet lfgProposalResult(uint32_t proposalId, bool accept) {
    auto p = make(Opcode::CMSG_LFG_PROPOSAL_RESULT); p.writeUInt32(proposalId); p.writeUInt8(accept ? 1 : 0); return p;
}
// CMSG_LFG_SET_BOOT_VOTE - AC WorldSession::HandleLfgSetBootVoteOpcode: bool agree.
network::Packet lfgSetBootVote(bool agree) {
    auto p = make(Opcode::CMSG_LFG_SET_BOOT_VOTE); p.writeUInt8(agree ? 1 : 0); return p;
}
// CMSG_LFG_SET_ROLES - AC WorldSession::HandleLfgSetRolesOpcode: uint8 roles.
network::Packet lfgSetRoles(uint8_t roles) {
    auto p = make(Opcode::CMSG_LFG_SET_ROLES); p.writeUInt8(roles); return p;
}
// CMSG_LFG_TELEPORT - AC WorldSession::HandleLfgTeleportOpcode: bool out (1 leaves the dungeon).
network::Packet lfgTeleport(bool out) {
    auto p = make(Opcode::CMSG_LFG_TELEPORT); p.writeUInt8(out ? 1 : 0); return p;
}
// CMSG_SET_LFG_COMMENT - AC WorldSession::HandleLfgSetCommentOpcode: std::string comment.
network::Packet setLfgComment(const std::string& comment) {
    auto p = make(Opcode::CMSG_SET_LFG_COMMENT); p.writeString(comment); return p;
}

// ---- items, vendors, loot, mail items ----
// CMSG_BUY_ITEM_IN_SLOT - AC WorldPackets::Item::BuyItemInSlot::Read: VendorGuid, uint32 Item, uint32 Slot,
// BagGuid, uint8 BagSlot, uint32 Count.
network::Packet buyItemInSlot(uint64_t vendorGuid, uint32_t itemId, uint32_t vendorSlot, uint64_t bagGuid,
                              uint8_t bagSlot, uint32_t count) {
    auto p = make(Opcode::CMSG_BUY_ITEM_IN_SLOT);
    p.writeUInt64(vendorGuid); p.writeUInt32(itemId); p.writeUInt32(vendorSlot);
    p.writeUInt64(bagGuid); p.writeUInt8(bagSlot); p.writeUInt32(count);
    return p;
}
// CMSG_CANCEL_TEMP_ENCHANTMENT - AC WorldPackets::Item::CancelTempEnchantment::Read: uint32 EquipmentSlot.
network::Packet cancelTempEnchantment(uint32_t equipmentSlot) {
    auto p = make(Opcode::CMSG_CANCEL_TEMP_ENCHANTMENT); p.writeUInt32(equipmentSlot); return p;
}
// CMSG_DESTROYITEM - AC WorldPackets::Item::DestroyItem::Read: uint8 Bag, Slot, Count, Data1, Data2, Data3
// (Count 0 destroys the whole stack).
network::Packet destroyItem(uint8_t bag, uint8_t slot, uint8_t count) {
    auto p = make(Opcode::CMSG_DESTROYITEM);
    p.writeUInt8(bag); p.writeUInt8(slot); p.writeUInt8(count); p.writeUInt8(0); p.writeUInt8(0); p.writeUInt8(0);
    return p;
}
// CMSG_ITEM_REFUND_INFO - AC WorldPackets::Item::ItemRefundInfo::Read: ItemGuid.
network::Packet itemRefundInfo(uint64_t itemGuid) {
    auto p = make(Opcode::CMSG_ITEM_REFUND_INFO); p.writeUInt64(itemGuid); return p;
}
// CMSG_ITEM_REFUND - AC WorldPackets::Item::ItemRefund::Read: ItemGuid.
network::Packet itemRefund(uint64_t itemGuid) {
    auto p = make(Opcode::CMSG_ITEM_REFUND); p.writeUInt64(itemGuid); return p;
}
// CMSG_ITEM_TEXT_QUERY - AC WorldSession::HandleItemTextQuery: `recvData >> itemGuid`.
network::Packet itemTextQuery(uint64_t itemGuid) {
    auto p = make(Opcode::CMSG_ITEM_TEXT_QUERY); p.writeUInt64(itemGuid); return p;
}
// CMSG_LOOT_MASTER_GIVE - AC WorldSession::HandleLootMasterGiveOpcode: lootguid, uint8 slotid, target_playerguid.
network::Packet lootMasterGive(uint64_t lootGuid, uint8_t slot, uint64_t targetGuid) {
    auto p = make(Opcode::CMSG_LOOT_MASTER_GIVE); p.writeUInt64(lootGuid); p.writeUInt8(slot); p.writeUInt64(targetGuid); return p;
}
// CMSG_MAIL_CREATE_TEXT_ITEM - AC WorldSession::HandleMailCreateTextItem: ObjectGuid mailbox, uint32 mailId.
network::Packet mailCreateTextItem(uint64_t mailboxGuid, uint32_t mailId) {
    auto p = make(Opcode::CMSG_MAIL_CREATE_TEXT_ITEM); p.writeUInt64(mailboxGuid); p.writeUInt32(mailId); return p;
}
// CMSG_WRAP_ITEM - AC WorldPackets::Item::WrapItem::Read: uint8 GiftBag, GiftSlot, ItemBag, ItemSlot.
network::Packet wrapItem(uint8_t giftBag, uint8_t giftSlot, uint8_t itemBag, uint8_t itemSlot) {
    auto p = make(Opcode::CMSG_WRAP_ITEM);
    p.writeUInt8(giftBag); p.writeUInt8(giftSlot); p.writeUInt8(itemBag); p.writeUInt8(itemSlot);
    return p;
}

// ---- GM survey ----
// CMSG_GMSURVEY_SUBMIT - AC WorldSession::HandleGMSurveySubmit: uint32 mainSurvey, up to ten { uint32
// subSurveyId, uint8 rank, string comment } ended by a zero id (no zero after the tenth), string comment.
// The body is GmSurvey::buildSubmit's.
network::Packet gmSurveySubmit(const std::vector<uint8_t>& body) {
    auto p = make(Opcode::CMSG_GMSURVEY_SUBMIT);
    if (!body.empty()) p.writeBytes(body.data(), body.size());
    return p;
}

// ---- chat, guild, petitions ----
// CMSG_CHAT_IGNORED - AC WorldSession::HandleChatIgnoredOpcode: ObjectGuid iguid, uint8 unk.
network::Packet chatIgnored(uint64_t senderGuid, uint8_t unk) {
    auto p = make(Opcode::CMSG_CHAT_IGNORED); p.writeUInt64(senderGuid); p.writeUInt8(unk); return p;
}
// CMSG_GUILD_BANK_UPDATE_TAB - AC WorldPackets::Guild::GuildBankUpdateTab::Read: Banker, uint8 BankTab, Name, Icon.
network::Packet guildBankUpdateTab(uint64_t bankerGuid, uint8_t tab, const std::string& name, const std::string& icon) {
    auto p = make(Opcode::CMSG_GUILD_BANK_UPDATE_TAB);
    p.writeUInt64(bankerGuid); p.writeUInt8(tab); p.writeString(name); p.writeString(icon);
    return p;
}
// CMSG_GUILD_INFO_TEXT - AC WorldPackets::Guild::GuildUpdateInfoText::Read: InfoText.
network::Packet guildInfoText(const std::string& text) {
    auto p = make(Opcode::CMSG_GUILD_INFO_TEXT); p.writeString(text); return p;
}
// CMSG_GUILD_RANK - AC WorldPackets::Guild::GuildSetRankPermissions::Read: uint32 RankID, uint32 Flags, RankName,
// uint32 WithdrawGoldLimit, GUILD_BANK_MAX_TABS (6) x { uint32 TabFlags, uint32 TabWithdrawItemLimit }.
network::Packet guildRank(uint32_t rankId, uint32_t rights, const std::string& name, uint32_t goldLimit,
                          const uint32_t* tabRights, const uint32_t* tabSlots) {
    auto p = make(Opcode::CMSG_GUILD_RANK);
    p.writeUInt32(rankId); p.writeUInt32(rights); p.writeString(name); p.writeUInt32(goldLimit);
    for (int t = 0; t < 6; ++t) {
        p.writeUInt32(tabRights ? tabRights[t] : 0);
        p.writeUInt32(tabSlots ? tabSlots[t] : 0);
    }
    return p;
}
// CMSG_OFFER_PETITION - AC WorldSession::HandleOfferPetitionOpcode: uint32 junk, petitionguid, plguid.
network::Packet offerPetition(uint64_t petitionGuid, uint64_t targetGuid) {
    auto p = make(Opcode::CMSG_OFFER_PETITION); p.writeUInt32(0); p.writeUInt64(petitionGuid); p.writeUInt64(targetGuid); return p;
}
// CMSG_PETITION_SIGN - AC WorldSession::HandlePetitionSignOpcode: petitionGuid, uint8 unk.
network::Packet petitionSign(uint64_t petitionGuid) {
    auto p = make(Opcode::CMSG_PETITION_SIGN); p.writeUInt64(petitionGuid); p.writeUInt8(0); return p;
}
// CMSG_TURN_IN_PETITION - AC WorldSession::HandleTurnInPetitionOpcode: petitionGuid.
network::Packet turnInPetition(uint64_t petitionGuid) {
    auto p = make(Opcode::CMSG_TURN_IN_PETITION); p.writeUInt64(petitionGuid); return p;
}
// MSG_QUERY_GUILD_BANK_TEXT - AC WorldPackets::Guild::GuildBankTextQuery::Read: uint8 Tab.
network::Packet queryGuildBankText(uint8_t tab) {
    auto p = make(Opcode::MSG_QUERY_GUILD_BANK_TEXT); p.writeUInt8(tab); return p;
}

// CMSG_PETITION_SHOW_SIGNATURES - AC WorldSession::HandlePetitionShowSignOpcode: `recvData >> petitionguid` (the
// charter item's guid); the server answers with SMSG_PETITION_SHOW_SIGNATURES.
network::Packet petitionShowSignatures(uint64_t petitionItemGuid) {
    auto p = make(Opcode::CMSG_PETITION_SHOW_SIGNATURES); p.writeUInt64(petitionItemGuid); return p;
}
// CMSG_VOICE_SESSION_ENABLE - AC WorldSession::HandleVoiceSessionEnableOpcode: uint8 isVoiceEnabled,
// uint8 isMicrophoneEnabled (both skipped by AzerothCore).
network::Packet voiceSessionEnable(bool voiceEnabled, bool micEnabled) {
    auto p = make(Opcode::CMSG_VOICE_SESSION_ENABLE); p.writeUInt8(voiceEnabled ? 1 : 0); p.writeUInt8(micEnabled ? 1 : 0); return p;
}

// ---- chat channels ----
// AC ChannelHandler.cpp: HandleChannelList (CMSG_CHANNEL_LIST, and CMSG_CHANNEL_DISPLAY_LIST through
// HandleChannelDisplayListQuery), HandleChannelAnnouncements, HandleChannelModerateOpcode, HandleChannelOwner and
// HandleGetChannelMemberCount each read `recvPacket >> channelName` and nothing else.
network::Packet channelNameRequest(LogicalOpcode op, const std::string& channelName) {
    auto p = make(op); p.writeString(channelName); return p;
}
// CMSG_DECLINE_CHANNEL_INVITE - AC WorldSession::HandleChannelDeclineInvite reads nothing ("used only with
// EXTRA_LOGS"); the channel name sent before was never read.
network::Packet declineChannelInvite() { return make(Opcode::CMSG_DECLINE_CHANNEL_INVITE); }

// ---- 4.1903 misc requests ----
// CMSG_GRANT_LEVEL - AC WorldSession::HandleGrantLevel (ReferAFriendHandler.cpp): guid.ReadAsPacked() of the recruit.
network::Packet grantLevel(uint64_t recruitGuid) { auto p = make(Opcode::CMSG_GRANT_LEVEL); p.writePackedGuid(recruitGuid); return p; }
// CMSG_ACCEPT_LEVEL_GRANT - AC WorldSession::HandleAcceptGrantLevel: guid.ReadAsPacked() of the granting friend.
network::Packet acceptLevelGrant(uint64_t mentorGuid) { auto p = make(Opcode::CMSG_ACCEPT_LEVEL_GRANT); p.writePackedGuid(mentorGuid); return p; }
// CMSG_GMTICKET_UPDATETEXT - AC WorldSession::HandleGMTicketUpdateOpcode (TicketHandler.cpp): std::string message.
network::Packet gmTicketUpdateText(const std::string& text) { auto p = make(Opcode::CMSG_GMTICKET_UPDATETEXT); p.writeString(text); return p; }
// CMSG_SET_SAVED_INSTANCE_EXTEND - AC WorldSession::HandleSetSavedInstanceExtend (CalendarHandler.cpp): uint32 mapId,
// uint32 difficulty, uint8 toggleExtendOn.
network::Packet setSavedInstanceExtend(uint32_t mapId, uint32_t difficulty, bool extend) {
    auto p = make(Opcode::CMSG_SET_SAVED_INSTANCE_EXTEND); p.writeUInt32(mapId); p.writeUInt32(difficulty); p.writeUInt8(extend ? 1 : 0); return p;
}

// CMSG_GM_REPORT_LAG - AC WorldSession::HandleReportLag: lagType >> mapId >> x >> y >> z.
network::Packet gmReportLag(uint32_t lagType, uint32_t mapId, float x, float y, float z) {
    auto p = make(Opcode::CMSG_GM_REPORT_LAG); p.writeUInt32(lagType); p.writeUInt32(mapId);
    p.writeFloat(x); p.writeFloat(y); p.writeFloat(z); return p;
}

// CMSG_AUCTION_LIST_PENDING_SALES - AC WorldSession::HandleAuctionListPendingSales: read_skip<uint64>() (the auctioneer);
// the answer is SMSG_AUCTION_LIST_PENDING_SALES's count.
network::Packet auctionListPendingSales(uint64_t auctioneerGuid) {
    auto p = make(Opcode::CMSG_AUCTION_LIST_PENDING_SALES); p.writeUInt64(auctioneerGuid); return p;
}

// ---- P20 the last c2s opcodes AzerothCore handles ----
// CMSG_BUG - AC MiscHandler.cpp WorldSession::HandleBugOpcode: uint32 suggestion, uint32 contentlen, content,
// uint32 typelen, type (both lengths are read and not used; the strings are null-terminated); stored in bugreport.
network::Packet bugReport(bool suggestion, const std::string& content, const std::string& type) {
    auto p = make(Opcode::CMSG_BUG); p.writeUInt32(suggestion ? 1 : 0);
    p.writeUInt32(static_cast<uint32_t>(content.size() + 1)); p.writeString(content);
    p.writeUInt32(static_cast<uint32_t>(type.size() + 1)); p.writeString(type); return p;
}
// CMSG_SET_CHANNEL_WATCH - AC ChannelHandler.cpp WorldSession::HandleSetChannelWatch: `>> channelName`; the player's
// watch is cleared first (Player::ClearChannelWatch) and an empty name stops there, else Channel::AddWatching.
network::Packet setChannelWatch(const std::string& channelName) {
    auto p = make(Opcode::CMSG_SET_CHANNEL_WATCH); p.writeString(channelName); return p;
}
// CMSG_CLEAR_CHANNEL_WATCH - AC WorldSession::HandleClearChannelWatch: `>> channelName`, Channel::RemoveWatching.
network::Packet clearChannelWatch(const std::string& channelName) {
    auto p = make(Opcode::CMSG_CLEAR_CHANNEL_WATCH); p.writeString(channelName); return p;
}
// CMSG_EMOTE - AC ChatPackets.cpp WorldPackets::Chat::EmoteClient::Read: `>> EmoteID` (uint32); HandleEmoteOpcode
// accepts only EMOTE_ONESHOT_NONE (0) and EMOTE_ONESHOT_WAVE (3) and relays it with Unit::HandleEmoteCommand.
network::Packet emote(uint32_t emoteId) { auto p = make(Opcode::CMSG_EMOTE); p.writeUInt32(emoteId); return p; }
// CMSG_ENABLETAXI - AC Opcodes.cpp routes it to WorldSession::HandleTaxiQueryAvailableNodes: `>> guid` (uint64).
network::Packet enableTaxi(uint64_t npcGuid) { auto p = make(Opcode::CMSG_ENABLETAXI); p.writeUInt64(npcGuid); return p; }
// CMSG_UPDATE_PROJECTILE_POSITION - AC SpellHandler.cpp WorldSession::HandleUpdateProjectilePosition: casterGuid
// (uint64), uint32 spellId, uint8 castCount, float x, y, z (where the missile hits); the caster's current spell takes
// the new destination (RecalculateDelayMomentForDst) and SMSG_SET_PROJECTILE_POSITION goes to the set.
network::Packet updateProjectilePosition(uint64_t casterGuid, uint32_t spellId, uint8_t castCount, float x, float y, float z) {
    auto p = make(Opcode::CMSG_UPDATE_PROJECTILE_POSITION); p.writeUInt64(casterGuid); p.writeUInt32(spellId);
    p.writeUInt8(castCount); p.writeFloat(x); p.writeFloat(y); p.writeFloat(z); return p;
}
// MSG_MOVE_WORLDPORT_ACK - AC MovementHandler.cpp WorldSession::HandleMoveWorldportAckOpcode(WorldPacket& /*recvData*/)
// reads nothing (HandleMoveWorldportAck finishes the far teleport).
network::Packet moveWorldportAck() { return make(Opcode::MSG_MOVE_WORLDPORT_ACK); }

} // namespace request
} // namespace game
} // namespace wowee
