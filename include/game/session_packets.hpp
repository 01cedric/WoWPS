#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/handler_types.hpp"
#include "game/achievement_criteria.hpp"

namespace wowee {
namespace network { class Packet; }
namespace game {

/**
 * 4.1888 server packets that used to be read inline in their handlers, pulled
 * out so that a test can build each one in AzerothCore 4e80596's write order
 * and check the read field by field (tools/tests/wotlk_server_packets_ac_test.cpp).
 * The handlers call these and keep what they did with the fields.
 *
 * Each parser returns false when the fixed head is not there; a body cut short
 * keeps what was read before the cut.
 */

// ---- Dungeon finder (AC LFGHandler.cpp) ----

/// SMSG_LFG_JOIN_RESULT, WorldSession::SendLfgJoinResult:
/// uint32 result, uint32 state, then BuildPartyLockDungeonBlock only when the
/// lock map is not empty: uint8 players, per player { uint64 guid, uint32 n,
/// n x { uint32 entry, uint32 status } }. The locks are kept as LfgPartyLock
/// (handler_types.hpp) keys them, by dungeon id with the type byte stripped.
struct LfgJoinResultData {
    uint32_t result = 0;
    uint32_t state = 0;
    std::vector<LfgPartyLock> partyLocks;
};
bool parseLfgJoinResult(network::Packet& packet, LfgJoinResultData& out);

struct LfgRoleCheckMember {
    uint64_t guid = 0;
    bool ready = false;
    uint32_t roles = 0;
    uint8_t level = 0;
};

/// SMSG_LFG_ROLE_CHECK_UPDATE, WorldSession::SendLfgRoleCheckUpdate:
/// uint32 state, uint8 initiating, uint8 n, n x uint32 dungeon entry,
/// uint8 members, members x { uint64 guid, uint8 ready, uint32 roles, uint8 level }
/// with the leader first.
struct LfgRoleCheckData {
    uint32_t state = 0;
    bool initiating = false;
    std::vector<uint32_t> dungeonEntries;
    uint8_t memberCount = 0;
    std::vector<LfgRoleCheckMember> members;
};
bool parseLfgRoleCheckUpdate(network::Packet& packet, LfgRoleCheckData& out);

/// SMSG_LFG_UPDATE_PLAYER / SMSG_LFG_UPDATE_PARTY, WorldSession::SendLfgUpdatePlayer
/// and SendLfgUpdateParty: uint8 type, uint8 extraInfo, and when extraInfo
/// [party: uint8 join] uint8 queued, uint8 0, uint8 0, [party: 3 x uint8 0],
/// uint8 n, n x uint32 dungeon entry, cstring comment.
struct LfgUpdateData {
    uint8_t updateType = 0;
    bool extraInfo = false;
    bool joined = false;    ///< party only
    bool queued = false;
    std::vector<uint32_t> dungeonEntries;
    std::string comment;
};
bool parseLfgUpdate(network::Packet& packet, bool party, LfgUpdateData& out);

/// SMSG_LFG_QUEUE_STATUS, WorldSession::SendLfgQueueStatus.
struct LfgQueueStatusData {
    uint32_t dungeonEntry = 0;
    int32_t avgWait = 0;
    int32_t myWait = 0;
    int32_t waitTank = 0;
    int32_t waitHealer = 0;
    int32_t waitDps = 0;
    uint8_t needTank = 0;
    uint8_t needHealer = 0;
    uint8_t needDps = 0;
    uint32_t queuedSeconds = 0;
};
bool parseLfgQueueStatus(network::Packet& packet, LfgQueueStatusData& out);

/// SMSG_LFG_PROPOSAL_UPDATE, WorldSession::SendLfgUpdateProposal:
/// uint32 dungeon, uint8 state, uint32 id, uint32 encounters, uint8 silent,
/// uint8 n, n x { uint32 role, uint8 self, uint8 inDungeon, uint8 sameGroup,
/// uint8 answered, uint8 accepted }.
struct LfgProposalData {
    uint32_t dungeonEntry = 0;
    uint8_t state = 0;
    uint32_t proposalId = 0;
    uint32_t encounters = 0;
    bool silent = false;
    std::vector<LfgProposalMember> members;
};
bool parseLfgProposalUpdate(network::Packet& packet, LfgProposalData& out);

/// SMSG_LFG_PLAYER_REWARD, WorldSession::SendLfgPlayerReward.
bool parseLfgPlayerReward(network::Packet& packet, LfgCompletionReward& out);

/// SMSG_LFG_BOOT_PROPOSAL_UPDATE, WorldSession::SendLfgBootProposalUpdate.
struct LfgBootData {
    bool inProgress = false;
    bool didVote = false;
    bool myVote = false;
    uint64_t victim = 0;
    uint32_t totalVotes = 0;
    uint32_t agreeVotes = 0;
    uint32_t timeLeft = 0;
    uint32_t votesNeeded = 0;
    std::string reason;
};
bool parseLfgBootProposalUpdate(network::Packet& packet, LfgBootData& out);

// ---- Guild logs (AC GuildPackets.cpp) ----

/// MSG_GUILD_BANK_LOG_QUERY reply, GuildBankLogQueryResults::Write.
bool parseGuildBankLog(network::Packet& packet, uint8_t& tab, std::vector<GuildBankLogEntry>& out);

/// MSG_GUILD_EVENT_LOG_QUERY reply, GuildEventLogQueryResults::Write.
bool parseGuildEventLog(network::Packet& packet, std::vector<GuildEventLogEntry>& out);

// ---- Player session ----

/// One set of SMSG_EQUIPMENT_SET_LIST, Player::SendEquipmentSetList: packed set
/// guid, uint32 index, name, icon, 19 packed item guids where a guid of 1
/// means "leave this slot alone".
struct EquipmentSetRecord {
    uint64_t setGuid = 0;
    uint32_t setId = 0;
    std::string name;
    std::string iconName;
    std::array<uint64_t, 19> itemGuids{};
    uint32_t ignoreSlotMask = 0;
};
/// false for a count above MAX_EQUIPMENT_SET_INDEX (10), which the server never sends.
bool parseEquipmentSetList(network::Packet& packet, std::vector<EquipmentSetRecord>& out);

/// SMSG_SPELLENERGIZELOG, Unit::SendEnergizeSpellLog: packed victim, packed
/// caster, uint32 spell, uint32 power, int32 amount. fullGuids is TBC's
/// variant with plain uint64 guids.
struct SpellEnergizeData {
    uint64_t victim = 0;
    uint64_t caster = 0;
    uint32_t spellId = 0;
    uint32_t powerType = 0;
    int32_t amount = 0;
};
bool parseSpellEnergizeLog(network::Packet& packet, bool fullGuids, SpellEnergizeData& out);

/// SMSG_LOGIN_SETTIMESPEED, Player.cpp SendInitialPacketsBeforeAddToMap:
/// packed time, float speed, uint32 0 ("added in 3.1.2").
struct LoginTimeSpeedData {
    uint32_t packedTime = 0;
    float speed = 0.0f;
    uint32_t trailing = 0;
};
bool parseLoginSetTimeSpeed(network::Packet& packet, LoginTimeSpeedData& out);

// ---- Arena teams (AC ArenaTeam.cpp) ----

/// SMSG_ARENA_TEAM_QUERY_RESPONSE, ArenaTeam::Query: uint32 id, name, uint32 type, then background colour,
/// emblem style, emblem colour, border style, border colour (uint32 each).
struct ArenaTeamQueryData {
    uint32_t teamId = 0;
    std::string name;
    uint32_t type = 0;
    uint32_t backgroundColor = 0, emblemStyle = 0, emblemColor = 0, borderStyle = 0, borderColor = 0;
};
bool parseArenaTeamQueryResponse(network::Packet& packet, ArenaTeamQueryData& out);

/// SMSG_ARENA_TEAM_ROSTER, ArenaTeam::Roster: uint32 id, uint8 unk308, uint32 n, uint32 type, n x {uint64 guid,
/// uint8 online, name, uint32 0 captain / 1 member, uint8 level, uint8 class, 5 x uint32 week games, week wins,
/// season games, season wins, personal rating, [unk308: 2 x float]}.
bool parseArenaTeamRoster(network::Packet& packet, ArenaTeamRoster& out);

/// SMSG_ARENA_TEAM_STATS, ArenaTeam::SendStats: id, rating, week games, week wins, season games, season wins, rank.
bool parseArenaTeamStats(network::Packet& packet, ArenaTeamStats& out);

// ---- Quests and gossip (AC GossipDef.cpp, PlayerQuest.cpp, QuestPackets.cpp, QuestHandler.cpp) ----

/// SMSG_QUESTGIVER_STATUS, PlayerMenu::SendQuestGiverStatus: guid, uint8 status. SMSG_QUESTGIVER_STATUS_MULTIPLE,
/// Player::SendQuestGiverStatusMultiple: uint32 n, n x {guid, uint8 status}. readStatus reads one status the way
/// the active expansion writes it (pre-3.x servers write a uint32 that the parser maps); null reads the uint8.
struct QuestgiverStatusEntry { uint64_t guid = 0; uint8_t status = 0; };
using QuestStatusReader = uint8_t (*)(network::Packet&, void*);
bool parseQuestgiverStatus(network::Packet& packet, QuestgiverStatusEntry& out,
                           QuestStatusReader readStatus = nullptr, void* ctx = nullptr);
bool parseQuestgiverStatusMultiple(network::Packet& packet, std::vector<QuestgiverStatusEntry>& out,
                                   QuestStatusReader readStatus = nullptr, void* ctx = nullptr);

/// SMSG_GOSSIP_POI, PlayerMenu::SendPointOfInterest: uint32 flags, float x, float y, uint32 icon,
/// uint32 importance, name.
struct GossipPoiData { uint32_t flags = 0; float x = 0.0f, y = 0.0f; uint32_t icon = 0, importance = 0; std::string name; };
bool parseGossipPoi(network::Packet& packet, GossipPoiData& out);

/// SMSG_QUERY_QUESTS_COMPLETED_RESPONSE, WorldSession::HandleQueryQuestsCompleted: uint32 n, n x uint32 quest.
/// A count over 4096 is refused whole.
bool parseQueryQuestsCompletedResponse(network::Packet& packet, std::vector<uint32_t>& out);

/// SMSG_QUESTGIVER_QUEST_COMPLETE, QuestGiverQuestComplete::Write: quest, experience, money, honor, talents,
/// arena points (uint32 each). Servers before 3.x stop earlier; what is missing stays zero.
struct QuestRewardedData { uint32_t questId = 0, experience = 0, money = 0, honor = 0, talents = 0, arenaPoints = 0; };
bool parseQuestgiverQuestComplete(network::Packet& packet, QuestRewardedData& out);

/// SMSG_QUESTGIVER_QUEST_FAILED, QuestGiverQuestFailed::Write: uint32 quest, uint32 reason (InventoryResult).
bool parseQuestgiverQuestFailed(network::Packet& packet, uint32_t& questId, uint32_t& reason);

/// SMSG_QUESTUPDATE_COMPLETE (QuestUpdateComplete) and SMSG_QUESTUPDATE_FAILEDTIMER (QuestUpdateFailedTimer):
/// the uint32 quest id alone.
bool parseQuestIdOnly(network::Packet& packet, uint32_t& questId);

/// SMSG_QUEST_CONFIRM_ACCEPT, QuestConfirmAccept::Write: uint32 quest, title, uint64 sharer.
struct QuestConfirmAcceptData { uint32_t questId = 0; std::string title; uint64_t sharerGuid = 0; };
bool parseQuestConfirmAccept(network::Packet& packet, QuestConfirmAcceptData& out);

/// SMSG_QUESTUPDATE_ADD_KILL, QuestUpdateAddKill::Write: quest, entry (a gameobject as id | 0x80000000),
/// current count, required count (uint32 each), uint64 objective guid. The last two are optional for old cores.
struct QuestAddKillData { uint32_t questId = 0, entry = 0, count = 0, required = 0; uint64_t objectGuid = 0; };
bool parseQuestUpdateAddKill(network::Packet& packet, QuestAddKillData& out);

// ---- One-field notices (each AC writer named at the parser and in the test) ----

/// A uint64 guid alone: SMSG_BATTLEGROUND_PLAYER_JOINED / _LEFT (BattlegroundMgr::BuildPlayerJoined/Left...Packet).
bool parseGuidNotice(network::Packet& packet, uint64_t& guid);
/// A uint32 alone: SMSG_CORPSE_RECLAIM_DELAY (Player::SendCorpseReclaimDelay), SMSG_BARBER_SHOP_RESULT
/// (WorldSession::HandleAlterAppearance), SMSG_CLIENTCACHE_VERSION (WorldSession::SendClientCacheVersion).
bool parseUInt32Notice(network::Packet& packet, uint32_t& value);
/// A uint8 alone: SMSG_EQUIPMENT_SET_USE_RESULT (WorldSession::HandleEquipmentSetUse), SMSG_CHARACTER_LOGIN_FAILED
/// (WorldSession::SendCharLoginFailed: `data << uint8(reason)`).
bool parseUInt8Notice(network::Packet& packet, uint8_t& value);

/// SMSG_PVP_CREDIT, Player::RewardHonor: uint32 honor, uint64 victim guid, uint32 victim rank.
struct PvpCreditData { uint32_t honor = 0; uint64_t victimGuid = 0; uint32_t victimRank = 0; };
bool parsePvpCredit(network::Packet& packet, PvpCreditData& out);

// ---- Battleground scoreboard (AC Battleground.cpp, Arena.cpp) ----

/// MSG_PVP_LOG_DATA (server to client), Battleground::BuildPvPLogDataPacket: uint8 type (1 arena); for an arena
/// both teams' ArenaTeamScore::BuildRatingInfoBlock (uint32 rating lost, uint32 rating won, uint32 matchmaker
/// rating), then both BuildTeamInfoBlock (team name); uint8 ended [uint8 winner]; uint32 n; n rows, each
/// BattlegroundScore::AppendToPacket (guid, killing blows, honorable kills, deaths, bonus honor, damage, healing)
/// or ArenaScore::AppendToPacket (guid, killing blows, uint8 team, damage, healing), then BuildObjectivesBlock
/// (uint32 count, count x uint32). wotlkArena=false keeps the pre-3.x arena head (5 x uint32 + name per team).
/// Names are not on the wire; the caller fills BgPlayerScore::name.
bool parsePvpLogData(network::Packet& packet, BgScoreboardData& out, bool wotlkArena = true);

// ---- 4.1904 character customize, faction and race change replies (AC CharacterHandler.cpp) ----

/// SMSG_CHAR_CUSTOMIZE (WorldSession::SendCharCustomize) and SMSG_CHAR_FACTION_CHANGE (SendCharFactionChange):
/// uint8 result, and on RESPONSE_SUCCESS guid, name, gender, skin, face, hair style, hair colour, facial hair, then
/// (faction change only) race.
struct CharChangeResultData {
    uint8_t result = 0; uint64_t guid = 0; std::string name;
    uint8_t gender = 0, skin = 0, face = 0, hairStyle = 0, hairColor = 0, facialHair = 0, race = 0;
};
bool parseCharChangeResult(network::Packet& packet, bool withRace, CharChangeResultData& out);

// ---- 4.1903 achievements and misc notices ----

/// SMSG_ALL_ACHIEVEMENT_DATA (AchievementMgr::SendAllAchievementData) and the body of
/// SMSG_RESPOND_INSPECT_ACHIEVEMENTS (SendRespondInspectAchievements: packed guid first), both
/// AchievementMgr::BuildAllDataPacket: { uint32 id, packed time } until int32 -1, then criteria records
/// (achievement_criteria.hpp readCriteriaProgressTail) until int32 -1.
struct AchievementDataBlock {
    std::vector<std::pair<uint32_t, uint32_t>> earned;   // id, packed date
    std::vector<CriteriaProgressRecord> criteria;
};
bool parseAllAchievementData(network::Packet& packet, AchievementDataBlock& out);
bool parseRespondInspectAchievements(network::Packet& packet, uint64_t& inspected, AchievementDataBlock& out);

// ---- 4.1902 auction notices (AC AuctionHouseHandler.cpp) ----

/// SMSG_AUCTION_OWNER_NOTIFICATION, WorldSession::SendAuctionOwnerNotification: uint32 auction id, uint32 bid,
/// uint32 0, uint64 0, uint32 item template, uint32 0, float 0.
struct AuctionOwnerNotificationData { uint32_t auctionId = 0, bid = 0, unk = 0; uint64_t unkGuid = 0; uint32_t itemEntry = 0, unk2 = 0; float unkTime = 0; };
bool parseAuctionOwnerNotification(network::Packet& packet, AuctionOwnerNotificationData& out);
/// SMSG_AUCTION_BIDDER_NOTIFICATION, WorldSession::SendAuctionBidderNotification: uint32 location (the house),
/// uint32 auction id, uint64 bidder, uint32 bid sum, uint32 diff, uint32 item template, uint32 0 (the client reads it
/// as the random property).
struct AuctionBidderNotificationData { uint32_t location = 0, auctionId = 0; uint64_t bidder = 0; uint32_t bidSum = 0, diff = 0, itemEntry = 0; int32_t randomProperty = 0; };
bool parseAuctionBidderNotification(network::Packet& packet, AuctionBidderNotificationData& out);

// ---- 4.1902 item and mail notices (AC ItemHandler.cpp, Player.cpp) ----

/// SMSG_ITEM_NAME_QUERY_RESPONSE, WorldSession::HandleItemNameQueryOpcode: uint32 item id, string name, uint32
/// InventoryType.
struct ItemNameQueryData { uint32_t itemId = 0; std::string name; uint32_t inventoryType = 0; };
bool parseItemNameQueryResponse(network::Packet& packet, ItemNameQueryData& out);
/// SMSG_ITEM_REFUND_INFO_RESPONSE, Player::SendRefundInfo: guid, money, honor, arena, 5 x { item, count }, uint32 0,
/// played seconds since the purchase. SMSG_ITEM_REFUND_RESULT, Player::RefundItem: guid, uint32 result, and on success
/// (result 0) money, honor, arena, 5 x { item, count }.
struct ItemRefundData {
    uint64_t itemGuid = 0; uint32_t result = 0, money = 0, honor = 0, arena = 0;
    std::array<std::pair<uint32_t, uint32_t>, 5> items{}; uint32_t playedSincePurchase = 0;
};
bool parseItemRefundInfoResponse(network::Packet& packet, ItemRefundData& out);
bool parseItemRefundResult(network::Packet& packet, ItemRefundData& out);
/// SMSG_SEND_MAIL_RESULT, Player::SendMailResult: mail id, action, error, then the equip error with
/// MAIL_ERR_EQUIP_ERROR (1), else with MAIL_ITEM_TAKEN (2) the item's low guid and count.
struct SendMailResultData { uint32_t mailId = 0, action = 0, error = 0, equipError = 0, itemGuidLow = 0, itemCount = 0; };
bool parseSendMailResult(network::Packet& packet, SendMailResultData& out);
/// SMSG_ITEM_TEXT_QUERY_RESPONSE, WorldSession::HandleItemTextQuery: uint8 0 (has text), guid, text; or uint8 1.
struct ItemTextQueryData { bool hasText = false; uint64_t itemGuid = 0; std::string text; };
bool parseItemTextQueryResponse(network::Packet& packet, ItemTextQueryData& out);

} // namespace game
} // namespace wowee
