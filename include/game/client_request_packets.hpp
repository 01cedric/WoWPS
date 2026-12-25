#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace wowee {
namespace network { class Packet; }
namespace game { enum class LogicalOpcode : uint16_t; }
namespace game {

/**
 * 4.1892 client requests that used to be built inline at their call sites (one or two writes each), pulled out so
 * that tools/tests/wotlk_client_packets_ac_test.cpp can read every one back in the order AzerothCore 4e80596's
 * handler reads it. Each builder names that handler; the call sites send what these return and keep their own
 * guards (in world, socket, local realm) as before.
 */
namespace request {

// ---- world session (AC MiscHandler.cpp / QueryHandler.cpp) ----
network::Packet areaTrigger(uint32_t triggerId);
network::Packet cancelMountAura();
network::Packet nextCinematicCamera();
network::Packet completeCinematic();
network::Packet farSight(bool apply);
network::Packet hearthAndResurrect();
network::Packet instanceLockResponse(bool accept);
network::Packet npcTextQuery(uint32_t textId, uint64_t npcGuid);
network::Packet questPoiQuery(const std::vector<uint32_t>& questIds);
network::Packet readyForAccountDataTimes();
network::Packet resetInstances();
network::Packet setActionBarToggles(uint8_t mask);
network::Packet worldStateUiTimerUpdate();
network::Packet zoneUpdate(uint32_t zoneId);
network::Packet corpseQuery();
network::Packet setDungeonDifficulty(uint32_t mode);
network::Packet setRaidDifficulty(uint32_t mode);

// ---- PvP and arena (AC ArenaTeamHandler.cpp, BattleGroundHandler.cpp, BattlefieldHandler.cpp) ----
network::Packet arenaTeamAccept();
network::Packet arenaTeamDecline();
network::Packet arenaTeamInvite(uint32_t teamId, const std::string& name);
network::Packet arenaTeamLeave(uint32_t teamId);
network::Packet arenaTeamRemove(uint32_t teamId, const std::string& name);
network::Packet arenaTeamLeader(uint32_t teamId, const std::string& name);
network::Packet arenaTeamDisband(uint32_t teamId);
network::Packet arenaTeamRoster(uint32_t teamId);
network::Packet battlefieldPort(uint8_t arenaType, uint32_t bgTypeId, bool enter);
network::Packet battlemasterJoin(uint64_t battlemasterGuid, uint32_t bgTypeId, uint32_t instanceId, bool asGroup);
network::Packet battlefieldList(uint32_t bgTypeId, bool wotlkTrailer);
network::Packet reportPvpAfk(uint64_t playerGuid);
network::Packet leaveBattlefield(uint32_t bgTypeId);
network::Packet pvpLogDataRequest();
network::Packet battlemasterJoinArena(uint64_t battlemasterGuid, uint8_t arenaSlot, bool asGroup, bool rated);
network::Packet battlefieldMgrQueueInviteResponse(uint32_t battleId, bool accept);
network::Packet battlefieldMgrEntryInviteResponse(uint32_t battleId, bool accept);
network::Packet battlefieldMgrExitRequest(uint32_t battleId);

// ---- quests, gossip, NPC services (AC QuestHandler.cpp, NPCHandler.cpp) ----
network::Packet questgiverStatusQuery(uint64_t npcGuid);
network::Packet questgiverStatusMultipleQuery();
network::Packet questQuery(uint32_t questId);
network::Packet questLogRemoveQuest(uint8_t slot);
network::Packet questLogSwapQuest(uint8_t slot1, uint8_t slot2);
network::Packet questConfirmAccept(uint32_t questId);
network::Packet pushQuestToParty(uint32_t questId);
network::Packet queryQuestsCompleted();
network::Packet repairItem(uint64_t vendorGuid, uint64_t itemGuid, bool guildBank, bool withGuildBankByte);
network::Packet stableSwapPet(uint64_t npcGuid, uint32_t petNumber);
network::Packet buyStableSlot(uint64_t npcGuid);

// ---- character (AC CharacterHandler.cpp) ----
network::Packet charDelete(uint64_t characterGuid);
struct EquipmentSetUseSlot { uint64_t itemGuid = 0; uint8_t srcBag = 0xFF; uint8_t srcSlot = 0; };
network::Packet equipmentSetUse(const std::array<EquipmentSetUseSlot, 19>& slots);
network::Packet equipmentSetSave(uint64_t setGuid, uint32_t index, const std::string& name,
                                 const std::string& iconName, const std::array<uint64_t, 19>& itemGuids);
network::Packet equipmentSetDelete(uint64_t setGuid);
network::Packet removeGlyph(uint32_t slot);
network::Packet setFactionAtWar(uint32_t repListId, bool atWar);
network::Packet setFactionInactive(uint32_t repListId, bool inactive);
network::Packet setWatchedFaction(int32_t repListId);
network::Packet tutorialFlag(uint32_t flag);
network::Packet tutorialReset();
network::Packet tutorialClear();
network::Packet battlefieldStatus();
network::Packet lfgGetStatus();
network::Packet requestPetInfo();
network::Packet arenaTeamQuery(uint32_t teamId);
network::Packet getChannelMemberCount(const std::string& channel);
network::Packet setTaxiBenchmarkMode(bool on);
network::Packet itemNameQuery(uint32_t itemId, uint64_t guid);
network::Packet corpseMapPositionQuery(uint32_t corpseMapId);

// ---- combat, spells, pets (AC CombatHandler.cpp, SpellHandler.cpp, PetHandler.cpp, SkillHandler.cpp) ----
network::Packet cancelAutoRepeatSpell();
network::Packet gameobjReportUse(uint64_t goGuid);
network::Packet learnPreviewTalentsPet(uint64_t petGuid, const std::vector<std::pair<uint32_t, uint32_t>>& talentRanks);
network::Packet learnPreviewTalents(const std::vector<std::pair<uint32_t, uint32_t>>& talentRanks); // 4.1919
network::Packet getMirrorImageData(uint64_t imageGuid); // 4.1919
network::Packet petAbandon(uint64_t petGuid);
network::Packet petLearnTalent(uint64_t petGuid, uint32_t talentId, uint32_t rank0);
network::Packet petNameQuery(uint32_t petNumber, uint64_t petGuid);
network::Packet petSpellAutocast(uint64_t petGuid, uint32_t spellId, bool enabled);
network::Packet petStopAttack(uint64_t petGuid);
network::Packet selfRes();
network::Packet setSheathed(uint32_t sheathState);
network::Packet unlearnSkill(uint32_t skillId);

// ---- groups, loot, dungeon finder (AC GroupHandler.cpp, LFGHandler.cpp) ----
network::Packet groupAssistantLeader(uint64_t memberGuid, bool apply);
network::Packet groupChangeSubGroup(const std::string& name, uint8_t group0);
network::Packet groupSwapSubGroup(const std::string& first, const std::string& second);
network::Packet groupUninviteGuid(uint64_t memberGuid, const std::string& reason);
network::Packet partyAssignment(uint8_t assignment, bool apply, uint64_t memberGuid);
network::Packet lootRoll(uint64_t itemGuid, uint32_t slot, uint8_t rollType);
network::Packet optOutOfLoot(bool optOut);
network::Packet lfdPlayerLockInfoRequest();
network::Packet lfdPartyLockInfoRequest();
network::Packet lfgLeave();
network::Packet lfgProposalResult(uint32_t proposalId, bool accept);
network::Packet lfgSetBootVote(bool agree);
network::Packet lfgSetRoles(uint8_t roles);
network::Packet lfgTeleport(bool out);
network::Packet setLfgComment(const std::string& comment);

// ---- items, vendors, loot, mail items (AC ItemHandler.cpp, LootHandler.cpp, MailHandler.cpp) ----
network::Packet buyItemInSlot(uint64_t vendorGuid, uint32_t itemId, uint32_t vendorSlot, uint64_t bagGuid,
                              uint8_t bagSlot, uint32_t count);
network::Packet cancelTempEnchantment(uint32_t equipmentSlot);
network::Packet destroyItem(uint8_t bag, uint8_t slot, uint8_t count);
network::Packet itemRefundInfo(uint64_t itemGuid);
network::Packet itemRefund(uint64_t itemGuid);
network::Packet itemTextQuery(uint64_t itemGuid);
network::Packet lootMasterGive(uint64_t lootGuid, uint8_t slot, uint64_t targetGuid);
network::Packet mailCreateTextItem(uint64_t mailboxGuid, uint32_t mailId);
network::Packet wrapItem(uint8_t giftBag, uint8_t giftSlot, uint8_t itemBag, uint8_t itemSlot);

// ---- GM survey (AC TicketHandler.cpp) ----
/// CMSG_GMSURVEY_SUBMIT with the body GmSurvey::buildSubmit made (gm_survey.cpp).
network::Packet gmSurveySubmit(const std::vector<uint8_t>& body);

// ---- chat, guild, petitions (AC ChatHandler.cpp, GuildHandler.cpp, PetitionsHandler.cpp) ----
network::Packet chatIgnored(uint64_t senderGuid, uint8_t unk);
network::Packet guildBankUpdateTab(uint64_t bankerGuid, uint8_t tab, const std::string& name, const std::string& icon);
network::Packet guildInfoText(const std::string& text);
network::Packet guildRank(uint32_t rankId, uint32_t rights, const std::string& name, uint32_t goldLimit,
                          const uint32_t* tabRights, const uint32_t* tabSlots);
network::Packet offerPetition(uint64_t petitionGuid, uint64_t targetGuid);
network::Packet petitionSign(uint64_t petitionGuid);
network::Packet turnInPetition(uint64_t petitionGuid);
network::Packet queryGuildBankText(uint8_t tab);

network::Packet petitionShowSignatures(uint64_t petitionItemGuid);
network::Packet voiceSessionEnable(bool voiceEnabled, bool micEnabled);

// ---- chat channels (AC ChannelHandler.cpp) ----
/// CMSG_CHANNEL_LIST / CMSG_CHANNEL_DISPLAY_LIST / CMSG_CHANNEL_ANNOUNCEMENTS / CMSG_CHANNEL_MODERATE /
/// CMSG_CHANNEL_OWNER / CMSG_GET_CHANNEL_MEMBER_COUNT: the channel name alone.
network::Packet channelNameRequest(LogicalOpcode op, const std::string& channelName);
network::Packet declineChannelInvite();

// ---- 4.1903 misc requests (AC ReferAFriendHandler.cpp, TicketHandler.cpp, CalendarHandler.cpp) ----
network::Packet grantLevel(uint64_t recruitGuid);
network::Packet acceptLevelGrant(uint64_t mentorGuid);
network::Packet gmTicketUpdateText(const std::string& text);
network::Packet setSavedInstanceExtend(uint32_t mapId, uint32_t difficulty, bool extend);
/// 4.1906 CMSG_GM_REPORT_LAG - AC WorldSession::HandleReportLag (TicketHandler.cpp): uint32 lagType, uint32 mapId, float x, y, z.
network::Packet gmReportLag(uint32_t lagType, uint32_t mapId, float x, float y, float z);
/// 4.1906 CMSG_AUCTION_LIST_PENDING_SALES - AC WorldSession::HandleAuctionListPendingSales: the auctioneer guid (skipped).
network::Packet auctionListPendingSales(uint64_t auctioneerGuid);

// ---- P20 (AC MiscHandler.cpp, ChannelHandler.cpp, ChatPackets.cpp, TaxiHandler.cpp, SpellHandler.cpp, MovementHandler.cpp) ----
network::Packet bugReport(bool suggestion, const std::string& content, const std::string& type);
network::Packet setChannelWatch(const std::string& channelName);
network::Packet clearChannelWatch(const std::string& channelName);
network::Packet emote(uint32_t emoteId);
network::Packet enableTaxi(uint64_t npcGuid);
network::Packet updateProjectilePosition(uint64_t casterGuid, uint32_t spellId, uint8_t castCount, float x, float y, float z);
network::Packet moveWorldportAck();

} // namespace request
} // namespace game
} // namespace wowee
