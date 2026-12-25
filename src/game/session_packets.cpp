#include "game/session_packets.hpp"

#include "network/packet.hpp"

#include <algorithm>

namespace wowee {
namespace game {

// AC-layout: SMSG_LFG_JOIN_RESULT
// AzerothCore 4e80596 WorldSession::SendLfgJoinResult + BuildPartyLockDungeonBlock. The lock block
// was not read before 4.1888: a refused join said "Join failed" without saying whose lock refused it.
bool parseLfgJoinResult(network::Packet& packet, LfgJoinResultData& out) {
    out = LfgJoinResultData{};
    if (!packet.hasRemaining(8)) return false;
    out.result = packet.readUInt32();
    out.state = packet.readUInt32();
    if (!packet.hasRemaining(1)) return true;   // no lock map, no block
    const uint8_t players = packet.readUInt8();
    for (uint8_t i = 0; i < players && packet.hasRemaining(12); ++i) {
        LfgPartyLock p;
        p.guid = packet.readUInt64();
        const uint32_t n = packet.readUInt32();
        for (uint32_t j = 0; j < n && packet.hasRemaining(8); ++j) {
            const uint32_t entry = packet.readUInt32();
            const uint32_t status = packet.readUInt32();
            p.locks[entry & 0x00FFFFFFu] = status;
        }
        out.partyLocks.push_back(std::move(p));
    }
    return true;
}

// AC-layout: SMSG_LFG_ROLE_CHECK_UPDATE
// AzerothCore 4e80596 WorldSession::SendLfgRoleCheckUpdate. Before 4.1888 the member count was read
// and the members behind it were not.
bool parseLfgRoleCheckUpdate(network::Packet& packet, LfgRoleCheckData& out) {
    out = LfgRoleCheckData{};
    if (!packet.hasRemaining(6)) return false;
    out.state = packet.readUInt32();
    out.initiating = packet.readUInt8() != 0;
    const uint8_t dungeons = packet.readUInt8();
    for (uint8_t i = 0; i < dungeons && packet.hasRemaining(4); ++i)
        out.dungeonEntries.push_back(packet.readUInt32());
    if (!packet.hasRemaining(1)) return true;
    out.memberCount = packet.readUInt8();
    for (uint8_t i = 0; i < out.memberCount && packet.hasRemaining(14); ++i) {
        LfgRoleCheckMember m;
        m.guid = packet.readUInt64();
        m.ready = packet.readUInt8() != 0;
        m.roles = packet.readUInt32();
        m.level = packet.readUInt8();
        out.members.push_back(m);
    }
    return true;
}

// AC-layout: SMSG_LFG_UPDATE_PLAYER
// AC-layout: SMSG_LFG_UPDATE_PARTY
// AzerothCore 4e80596 WorldSession::SendLfgUpdatePlayer / SendLfgUpdateParty. Before 4.1888 the comment
// after the dungeon list was left on the wire.
bool parseLfgUpdate(network::Packet& packet, bool party, LfgUpdateData& out) {
    out = LfgUpdateData{};
    if (!packet.hasRemaining(2)) return false;
    out.updateType = packet.readUInt8();
    out.extraInfo = packet.readUInt8() != 0;
    if (!out.extraInfo) return true;
    if (!packet.hasRemaining(party ? 8 : 4)) return true;
    if (party) out.joined = packet.readUInt8() != 0;
    out.queued = packet.readUInt8() != 0;
    packet.readUInt8();
    packet.readUInt8();
    if (party) { packet.readUInt8(); packet.readUInt8(); packet.readUInt8(); }
    const uint8_t n = packet.readUInt8();
    for (uint8_t i = 0; i < n && packet.hasRemaining(4); ++i)
        out.dungeonEntries.push_back(packet.readUInt32());
    if (packet.hasData()) out.comment = packet.readString();
    return true;
}

// AC-layout: SMSG_LFG_QUEUE_STATUS
// AzerothCore 4e80596 WorldSession::SendLfgQueueStatus: 31 bytes.
bool parseLfgQueueStatus(network::Packet& packet, LfgQueueStatusData& out) {
    out = LfgQueueStatusData{};
    if (!packet.hasRemaining(31)) return false;
    out.dungeonEntry = packet.readUInt32();
    out.avgWait    = static_cast<int32_t>(packet.readUInt32());
    out.myWait     = static_cast<int32_t>(packet.readUInt32());
    out.waitTank   = static_cast<int32_t>(packet.readUInt32());
    out.waitHealer = static_cast<int32_t>(packet.readUInt32());
    out.waitDps    = static_cast<int32_t>(packet.readUInt32());
    out.needTank   = packet.readUInt8();
    out.needHealer = packet.readUInt8();
    out.needDps    = packet.readUInt8();
    out.queuedSeconds = packet.readUInt32();
    return true;
}

// AC-layout: SMSG_LFG_PROPOSAL_UPDATE
// AzerothCore 4e80596 WorldSession::SendLfgUpdateProposal.
bool parseLfgProposalUpdate(network::Packet& packet, LfgProposalData& out) {
    out = LfgProposalData{};
    if (!packet.hasRemaining(14)) return false;
    out.dungeonEntry = packet.readUInt32();
    out.state = packet.readUInt8();
    out.proposalId = packet.readUInt32();
    out.encounters = packet.readUInt32();
    out.silent = packet.readUInt8() != 0;
    const uint8_t n = packet.hasRemaining(1) ? packet.readUInt8() : 0;
    for (uint8_t i = 0; i < n && packet.hasRemaining(9); ++i) {
        LfgProposalMember m;
        m.role      = packet.readUInt32();
        m.isSelf    = packet.readUInt8() != 0;
        m.inDungeon = packet.readUInt8() != 0;
        m.sameGroup = packet.readUInt8() != 0;
        m.answered  = packet.readUInt8() != 0;
        m.accepted  = packet.readUInt8() != 0;
        out.members.push_back(m);
    }
    return true;
}

// AC-layout: SMSG_LFG_PLAYER_REWARD
// AzerothCore 4e80596 WorldSession::SendLfgPlayerReward: rdungeon, sdungeon, uint8 done, uint32 1,
// money, xp, uint32 0, uint32 0, uint8 n, n x { item, display, count }.
bool parseLfgPlayerReward(network::Packet& packet, LfgCompletionReward& out) {
    out = LfgCompletionReward{};
    if (!packet.hasRemaining(4 + 4 + 1 + 4 + 4 + 4 + 4 + 4 + 1)) return false;
    out.randomDungeonId = packet.readUInt32();
    out.dungeonId       = packet.readUInt32();
    out.done            = packet.readUInt8() != 0;
    packet.readUInt32();   // the constant 1
    out.money           = packet.readUInt32();
    out.xp              = packet.readUInt32();
    packet.readUInt32();
    packet.readUInt32();
    const uint8_t n = packet.readUInt8();
    for (uint8_t i = 0; i < n && packet.hasRemaining(12); ++i) {
        LfgCompletionReward::Item item;
        item.itemId    = packet.readUInt32();
        item.displayId = packet.readUInt32();
        item.count     = packet.readUInt32();
        out.items.push_back(item);
    }
    out.valid = true;
    return true;
}

// AC-layout: SMSG_LFG_BOOT_PROPOSAL_UPDATE
// AzerothCore 4e80596 WorldSession::SendLfgBootProposalUpdate.
bool parseLfgBootProposalUpdate(network::Packet& packet, LfgBootData& out) {
    out = LfgBootData{};
    if (!packet.hasRemaining(27)) return false;
    out.inProgress = packet.readUInt8() != 0;
    out.didVote    = packet.readUInt8() != 0;
    out.myVote     = packet.readUInt8() != 0;
    out.victim     = packet.readUInt64();
    out.totalVotes = packet.readUInt32();
    out.agreeVotes = packet.readUInt32();
    out.timeLeft   = packet.readUInt32();
    out.votesNeeded = packet.readUInt32();
    if (packet.hasData()) out.reason = packet.readString();
    return true;
}

// AC-layout: MSG_GUILD_BANK_LOG_QUERY
// AzerothCore 4e80596 GuildBankLogQueryResults::Write: uint8 tab, uint8 n, per entry int8 type,
// uint64 player, then item+count (deposit 1 / withdraw 2), item+count+uint8 tab (move 3 / move2 7)
// or uint32 money, then uint32 seconds ago.
bool parseGuildBankLog(network::Packet& packet, uint8_t& tab, std::vector<GuildBankLogEntry>& out) {
    out.clear();
    tab = 0;
    if (!packet.hasRemaining(2)) return false;
    tab = packet.readUInt8();
    const uint8_t count = packet.readUInt8();
    out.reserve(count);
    for (uint8_t i = 0; i < count; ++i) {
        if (!packet.hasRemaining(9)) break;
        GuildBankLogEntry e;
        e.type = packet.readUInt8();
        e.playerGuid = packet.readUInt64();
        switch (e.type) {
            case 1: case 2:
                if (!packet.hasRemaining(8)) return true;
                e.itemId = packet.readUInt32();
                e.count  = packet.readUInt32();
                break;
            case 3: case 7:
                if (!packet.hasRemaining(9)) return true;
                e.itemId   = packet.readUInt32();
                e.count    = packet.readUInt32();
                e.otherTab = packet.readUInt8();
                break;
            default:
                if (!packet.hasRemaining(4)) return true;
                e.count = packet.readUInt32();
                break;
        }
        if (!packet.hasRemaining(4)) break;
        e.secondsAgo = packet.readUInt32();
        out.push_back(e);
    }
    return true;
}

// AC-layout: MSG_GUILD_EVENT_LOG_QUERY
// AzerothCore 4e80596 GuildEventLogQueryResults::Write: the other guid for all but join (2) and
// leave (6), the rank only for promote (3) and demote (4).
bool parseGuildEventLog(network::Packet& packet, std::vector<GuildEventLogEntry>& out) {
    out.clear();
    if (!packet.hasRemaining(1)) return false;
    const uint8_t count = packet.readUInt8();
    out.reserve(count);
    for (uint8_t i = 0; i < count; ++i) {
        if (!packet.hasRemaining(9)) break;
        GuildEventLogEntry e;
        e.type = packet.readUInt8();
        e.playerGuid = packet.readUInt64();
        if (e.type != 2 && e.type != 6) {
            if (!packet.hasRemaining(8)) break;
            e.otherGuid = packet.readUInt64();
        }
        if (e.type == 3 || e.type == 4) {
            if (!packet.hasRemaining(1)) break;
            e.newRank = packet.readUInt8();
        }
        if (!packet.hasRemaining(4)) break;
        e.secondsAgo = packet.readUInt32();
        out.push_back(e);
    }
    return true;
}

// AC-layout: SMSG_EQUIPMENT_SET_LIST
// AzerothCore 4e80596 Player::SendEquipmentSetList: every guid packed, an ignored slot sent as guid 1.
bool parseEquipmentSetList(network::Packet& packet, std::vector<EquipmentSetRecord>& out) {
    out.clear();
    if (!packet.hasRemaining(4)) return false;
    const uint32_t count = packet.readUInt32();
    if (count > 10) { packet.skipAll(); return false; }
    out.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        if (!packet.hasRemaining(2)) break;
        EquipmentSetRecord es;
        es.setGuid = packet.readPackedGuid();
        if (!packet.hasRemaining(4)) break;
        es.setId = packet.readUInt32();
        es.name = packet.readString();
        es.iconName = packet.readString();
        for (int slot = 0; slot < 19; ++slot) {
            if (!packet.hasRemaining(1)) break;
            const uint64_t itemGuid = packet.readPackedGuid();
            if (itemGuid == 1) {
                es.ignoreSlotMask |= (1u << slot);
                es.itemGuids[slot] = 0;
            } else {
                es.itemGuids[slot] = itemGuid;
            }
        }
        out.push_back(std::move(es));
    }
    return true;
}

// AC-layout: SMSG_SPELLENERGIZELOG
// AzerothCore 4e80596 Unit::SendEnergizeSpellLog: packed victim, packed caster, uint32 spell,
// uint32 power, uint32 amount.
bool parseSpellEnergizeLog(network::Packet& packet, bool fullGuids, SpellEnergizeData& out) {
    out = SpellEnergizeData{};
    auto readGuid = [&](uint64_t& g) -> bool {
        if (fullGuids) {
            if (!packet.hasRemaining(8)) return false;
            g = packet.readUInt64();
            return true;
        }
        if (!packet.hasRemaining(1) || !packet.hasFullPackedGuid()) return false;
        g = packet.readPackedGuid();
        return true;
    };
    if (!readGuid(out.victim) || !readGuid(out.caster)) return false;
    if (!packet.hasRemaining(12)) return false;
    out.spellId = packet.readUInt32();
    out.powerType = packet.readUInt32();
    out.amount = static_cast<int32_t>(packet.readUInt32());
    return true;
}

// AC-layout: SMSG_LOGIN_SETTIMESPEED
// AzerothCore 4e80596 Player.cpp:11793: AppendPackedTime, float 0.01666667, uint32 0 "added in 3.1.2".
// The trailing uint32 was left on the wire before 4.1888.
bool parseLoginSetTimeSpeed(network::Packet& packet, LoginTimeSpeedData& out) {
    out = LoginTimeSpeedData{};
    if (!packet.hasRemaining(8)) return false;
    out.packedTime = packet.readUInt32();
    out.speed = packet.readFloat();
    if (packet.hasRemaining(4)) out.trailing = packet.readUInt32();
    return true;
}

// AC-layout: SMSG_ARENA_TEAM_QUERY_RESPONSE ArenaTeam::Query (ArenaTeam.cpp)
bool parseArenaTeamQueryResponse(network::Packet& packet, ArenaTeamQueryData& out) {
    if (!packet.hasRemaining(4)) return false;
    out.teamId = packet.readUInt32();
    out.name = packet.readString();
    if (!packet.hasRemaining(4)) return true;
    out.type = packet.readUInt32();
    // the five emblem fields after the type were left on the wire.
    if (packet.hasRemaining(20)) {
        out.backgroundColor = packet.readUInt32();
        out.emblemStyle = packet.readUInt32();
        out.emblemColor = packet.readUInt32();
        out.borderStyle = packet.readUInt32();
        out.borderColor = packet.readUInt32();
    }
    return true;
}

// AC-layout: SMSG_ARENA_TEAM_ROSTER ArenaTeam::Roster (ArenaTeam.cpp)
bool parseArenaTeamRoster(network::Packet& packet, ArenaTeamRoster& out) {
    if (!packet.hasRemaining(13)) return false;
    out.teamId = packet.readUInt32();
    // unk308: the server writes the two trailing floats per member only when it is set.
    const bool hasTrailingFloats = packet.readUInt8() != 0;
    const uint32_t memberCount = std::min(packet.readUInt32(), 100u);
    (void)packet.readUInt32();  // team type
    out.members.clear();
    out.members.reserve(memberCount);
    for (uint32_t i = 0; i < memberCount; ++i) {
        if (!packet.hasRemaining(12)) break;
        ArenaTeamMember m;
        m.guid = packet.readUInt64();
        m.online = packet.readUInt8() != 0;
        m.name = packet.readString();
        if (!packet.hasRemaining(6)) break;
        m.isCaptain = packet.readUInt32() == 0;  // 0 captain, 1 member
        m.level = packet.readUInt8();
        m.classId = packet.readUInt8();
        if (!packet.hasRemaining(20)) break;
        m.weekGames = packet.readUInt32();
        m.weekWins = packet.readUInt32();
        m.seasonGames = packet.readUInt32();
        m.seasonWins = packet.readUInt32();
        m.personalRating = packet.readUInt32();
        if (hasTrailingFloats) {
            if (!packet.hasRemaining(8)) break;
            (void)packet.readFloat();
            (void)packet.readFloat();
        }
        out.members.push_back(std::move(m));
    }
    return true;
}

// AC-layout: SMSG_ARENA_TEAM_STATS ArenaTeam::SendStats (ArenaTeam.cpp)
bool parseArenaTeamStats(network::Packet& packet, ArenaTeamStats& out) {
    if (!packet.hasRemaining(28)) return false;
    out.teamId = packet.readUInt32();
    out.rating = packet.readUInt32();
    out.weekGames = packet.readUInt32();
    out.weekWins = packet.readUInt32();
    out.seasonGames = packet.readUInt32();
    out.seasonWins = packet.readUInt32();
    out.rank = packet.readUInt32();
    return true;
}

// AC-layout: SMSG_QUESTGIVER_STATUS AzerothCore 4e80596 PlayerMenu::SendQuestGiverStatus: npcGUID, uint8 questStatus
bool parseQuestgiverStatus(network::Packet& packet, QuestgiverStatusEntry& out, QuestStatusReader readStatus,
                           void* ctx) {
    out = QuestgiverStatusEntry{};
    if (!packet.hasRemaining(9)) return false;
    out.guid = packet.readUInt64();
    out.status = readStatus ? readStatus(packet, ctx) : packet.readUInt8();
    return true;
}

// AC-layout: SMSG_QUESTGIVER_STATUS_MULTIPLE AzerothCore 4e80596 Player::SendQuestGiverStatusMultiple:
// uint32 count, then per visible questgiver its guid and uint8 status
bool parseQuestgiverStatusMultiple(network::Packet& packet, std::vector<QuestgiverStatusEntry>& out,
                                   QuestStatusReader readStatus, void* ctx) {
    out.clear();
    if (!packet.hasRemaining(4)) return false;
    const uint32_t n = packet.readUInt32();
    for (uint32_t i = 0; i < n && packet.hasRemaining(9); ++i) {
        QuestgiverStatusEntry e;
        e.guid = packet.readUInt64();
        e.status = readStatus ? readStatus(packet, ctx) : packet.readUInt8();
        out.push_back(e);
    }
    return true;
}

// AC-layout: SMSG_GOSSIP_POI AzerothCore 4e80596 PlayerMenu::SendPointOfInterest
bool parseGossipPoi(network::Packet& packet, GossipPoiData& out) {
    out = GossipPoiData{};
    if (!packet.hasRemaining(20)) return false;
    out.flags = packet.readUInt32();
    out.x = packet.readFloat();
    out.y = packet.readFloat();
    out.icon = packet.readUInt32();
    out.importance = packet.readUInt32();
    out.name = packet.hasRemaining(1) ? packet.readString() : std::string();
    return true;
}

// AC-layout: SMSG_QUERY_QUESTS_COMPLETED_RESPONSE AzerothCore 4e80596 WorldSession::HandleQueryQuestsCompleted
bool parseQueryQuestsCompletedResponse(network::Packet& packet, std::vector<uint32_t>& out) {
    out.clear();
    if (!packet.hasRemaining(4)) return false;
    const uint32_t n = packet.readUInt32();
    if (n > 4096) return false;
    for (uint32_t i = 0; i < n && packet.hasRemaining(4); ++i) out.push_back(packet.readUInt32());
    return true;
}

// AC-layout: SMSG_QUESTGIVER_QUEST_COMPLETE AzerothCore 4e80596 QuestGiverQuestComplete::Write (Player::SendQuestReward).
// only the quest id was read before; the five reward fields were left on the wire.
bool parseQuestgiverQuestComplete(network::Packet& packet, QuestRewardedData& out) {
    out = QuestRewardedData{};
    if (!packet.hasRemaining(4)) return false;
    out.questId = packet.readUInt32();
    uint32_t* rest[] = {&out.experience, &out.money, &out.honor, &out.talents, &out.arenaPoints};
    for (uint32_t* f : rest) { if (!packet.hasRemaining(4)) break; *f = packet.readUInt32(); }
    return true;
}

// AC-layout: SMSG_QUESTGIVER_QUEST_FAILED AzerothCore 4e80596 QuestGiverQuestFailed::Write: QuestId, FailureReason
bool parseQuestgiverQuestFailed(network::Packet& packet, uint32_t& questId, uint32_t& reason) {
    if (!packet.hasRemaining(8)) return false;
    questId = packet.readUInt32();
    reason = packet.readUInt32();
    return true;
}

// AC-layout: SMSG_QUESTUPDATE_COMPLETE / SMSG_QUESTUPDATE_FAILEDTIMER AzerothCore 4e80596 QuestUpdateComplete::Write,
// QuestUpdateFailedTimer::Write: QuestId alone
bool parseQuestIdOnly(network::Packet& packet, uint32_t& questId) {
    if (!packet.hasRemaining(4)) return false;
    questId = packet.readUInt32();
    return true;
}

// AC-layout: SMSG_QUEST_CONFIRM_ACCEPT AzerothCore 4e80596 QuestConfirmAccept::Write: QuestId, QuestTitle, PlayerGuid
bool parseQuestConfirmAccept(network::Packet& packet, QuestConfirmAcceptData& out) {
    out = QuestConfirmAcceptData{};
    if (!packet.hasRemaining(4)) return false;
    out.questId = packet.readUInt32();
    out.title = packet.hasRemaining(1) ? packet.readString() : std::string();
    if (packet.hasRemaining(8)) out.sharerGuid = packet.readUInt64();
    return true;
}

// AC-layout: SMSG_QUESTUPDATE_ADD_KILL AzerothCore 4e80596 QuestUpdateAddKill::Write: QuestId, CreatureEntry,
// CurrentCount, RequiredCount, ObjectiveGuid. 4.1892 the guid was left unread before.
bool parseQuestUpdateAddKill(network::Packet& packet, QuestAddKillData& out) {
    out = QuestAddKillData{};
    if (!packet.hasRemaining(12)) return false;
    out.questId = packet.readUInt32();
    out.entry = packet.readUInt32();
    out.count = packet.readUInt32();
    if (packet.hasRemaining(4)) out.required = packet.readUInt32();
    if (packet.hasRemaining(8)) out.objectGuid = packet.readUInt64();
    return true;
}

// AC-layout: SMSG_BATTLEGROUND_PLAYER_JOINED / SMSG_BATTLEGROUND_PLAYER_LEFT AzerothCore 4e80596
// BattlegroundMgr::BuildPlayerJoinedBattlegroundPacket / BuildPlayerLeftBattlegroundPacket: the player guid alone
bool parseGuidNotice(network::Packet& packet, uint64_t& guid) {
    if (!packet.hasRemaining(8)) return false;
    guid = packet.readUInt64();
    return true;
}

// AC-layout: SMSG_CORPSE_RECLAIM_DELAY AzerothCore 4e80596 Player::SendCorpseReclaimDelay `<< uint32(delay)`;
// SMSG_BARBER_SHOP_RESULT WorldSession::HandleAlterAppearance `<< uint32(result)`; SMSG_CLIENTCACHE_VERSION
// WorldSession::SendClientCacheVersion `<< uint32(version)`
bool parseUInt32Notice(network::Packet& packet, uint32_t& value) {
    if (!packet.hasRemaining(4)) return false;
    value = packet.readUInt32();
    return true;
}

// AC-layout: SMSG_EQUIPMENT_SET_USE_RESULT AzerothCore 4e80596 WorldSession::HandleEquipmentSetUse `<< uint8(errorId)`;
// SMSG_CHARACTER_LOGIN_FAILED WorldSession::SendCharLoginFailed `<< uint8(reason)`
bool parseUInt8Notice(network::Packet& packet, uint8_t& value) {
    if (!packet.hasRemaining(1)) return false;
    value = packet.readUInt8();
    return true;
}

// AC-layout: SMSG_PVP_CREDIT AzerothCore 4e80596 Player::RewardHonor: honor, victim_guid, victim_rank
bool parsePvpCredit(network::Packet& packet, PvpCreditData& out) {
    out = PvpCreditData{};
    if (!packet.hasRemaining(16)) return false;
    out.honor = packet.readUInt32();
    out.victimGuid = packet.readUInt64();
    out.victimRank = packet.readUInt32();
    return true;
}

// AC-layout: MSG_PVP_LOG_DATA
// AzerothCore 4e80596 Battleground::BuildPvPLogDataPacket, read inline in SocialHandler::handlePvpLogData
// before. Both rating blocks come before both names; ended and winner come before the player count; an arena row
// carries a team byte and no honor columns, a battleground row the reverse.
bool parsePvpLogData(network::Packet& packet, BgScoreboardData& out, bool wotlkArena) {
    out = BgScoreboardData{};
    if (!packet.hasRemaining(1)) return false;
    out.isArena = packet.readUInt8() != 0;
    if (out.isArena && wotlkArena) {
        // ArenaTeamScore::BuildRatingInfoBlock x2: ratingLost, ratingWon, MatchmakerRating. The 3.3.5a frame takes
        // the first two as old / new rating and subtracts them ("client will calculate rating change itself").
        for (auto& t : out.arenaTeams) {
            if (!packet.hasRemaining(12)) return true;
            t.ratingBefore = packet.readUInt32();
            t.hasRatingBefore = true;
            t.newRating = packet.readUInt32();
            t.ratingChange = t.newRating - t.ratingBefore;
            t.matchmakerRating = packet.readUInt32();
            t.hasMatchmakerRating = true;
        }
        for (auto& t : out.arenaTeams) {            // BuildTeamInfoBlock x2: TeamName
            if (!packet.hasRemaining(1)) return true;
            t.teamName = packet.readString();
        }
    } else if (out.isArena) {
        for (auto& t : out.arenaTeams) {
            if (!packet.hasRemaining(20)) return true;
            t.ratingChange = packet.readUInt32();
            t.newRating = packet.readUInt32();
            packet.readUInt32(); packet.readUInt32(); packet.readUInt32();
            t.teamName = packet.hasRemaining(1) ? packet.readString() : "";
        }
    }
    if (!packet.hasRemaining(1)) return true;
    out.hasWinner = packet.readUInt8() != 0;        // STATUS_WAIT_LEAVE: bg ended
    if (out.hasWinner) {
        if (!packet.hasRemaining(1)) return true;
        out.winner = packet.readUInt8();            // GetWinner()
    }
    if (!packet.hasRemaining(4)) return true;
    const uint32_t n = packet.readUInt32();
    out.players.reserve(std::min<uint32_t>(n, 80));
    for (uint32_t i = 0; i < n && packet.hasRemaining(12); ++i) {
        BgPlayerScore ps;
        ps.guid = packet.readUInt64();
        ps.killingBlows = packet.readUInt32();
        if (out.isArena) {                          // ArenaScore::AppendToPacket
            if (!packet.hasRemaining(1)) { out.players.push_back(std::move(ps)); break; }
            ps.team = packet.readUInt8();
            ps.hasTeam = true;
        } else {                                    // BattlegroundScore::AppendToPacket
            if (!packet.hasRemaining(12)) { out.players.push_back(std::move(ps)); break; }
            ps.honorableKills = packet.readUInt32();
            ps.deaths = packet.readUInt32();
            ps.bonusHonor = packet.readUInt32();
        }
        if (!packet.hasRemaining(8)) { out.players.push_back(std::move(ps)); break; }
        ps.damageDone = packet.readUInt32();
        ps.healingDone = packet.readUInt32();
        if (packet.hasRemaining(4)) {               // BuildObjectivesBlock: count, count x value
            const uint32_t statCount = packet.readUInt32();
            for (uint32_t s = 0; s < statCount && packet.hasRemaining(4); ++s)
                ps.bgStats.emplace_back(std::string(), packet.readUInt32());
        }
        out.players.push_back(std::move(ps));
    }
    return true;
}

// AC-layout: SMSG_CHAR_CUSTOMIZE AzerothCore 4e80596 WorldSession::SendCharCustomize: uint8 result, and on success
// Guid, Name, Gender, Skin, Face, HairStyle, HairColor, FacialHair.
// AC-layout: SMSG_CHAR_FACTION_CHANGE AzerothCore 4e80596 WorldSession::SendCharFactionChange: the same, then Race.
bool parseCharChangeResult(network::Packet& packet, bool withRace, CharChangeResultData& out) {
    out = CharChangeResultData{};
    if (!packet.hasRemaining(1)) return false;
    out.result = packet.readUInt8();
    if (out.result != 0 || !packet.hasRemaining(8)) return true;   // RESPONSE_SUCCESS is 0
    out.guid = packet.readUInt64();
    out.name = packet.readString();
    if (!packet.hasRemaining(withRace ? 7 : 6)) return true;
    out.gender = packet.readUInt8(); out.skin = packet.readUInt8(); out.face = packet.readUInt8();
    out.hairStyle = packet.readUInt8(); out.hairColor = packet.readUInt8(); out.facialHair = packet.readUInt8();
    if (withRace) out.race = packet.readUInt8();
    return true;
}

// AC-layout: SMSG_ALL_ACHIEVEMENT_DATA AzerothCore 4e80596 AchievementMgr::BuildAllDataPacket: uint32 id,
// AppendPackedTime per completed achievement, int32(-1); per criteria uint32 id, appendPackGUID(counter), player
// pack guid, uint32 0, AppendPackedTime, uint32 elapsed, uint32 elapsed; int32(-1).
bool parseAllAchievementData(network::Packet& packet, AchievementDataBlock& out) {
    out = AchievementDataBlock{};
    while (packet.hasRemaining(4)) {
        const uint32_t id = packet.readUInt32();
        if (id == 0xFFFFFFFFu) break;
        if (!packet.hasRemaining(4)) return false;
        out.earned.emplace_back(id, packet.readUInt32());
    }
    while (packet.hasRemaining(4)) {
        const uint32_t id = packet.readUInt32();
        if (id == 0xFFFFFFFFu) break;
        CriteriaProgressRecord rec; rec.criteriaId = id;
        if (!readCriteriaProgressTail(packet, rec)) return false;
        out.criteria.push_back(rec);
    }
    return true;
}
// AC-layout: SMSG_RESPOND_INSPECT_ACHIEVEMENTS AzerothCore 4e80596 AchievementMgr::SendRespondInspectAchievements:
// the inspected player's pack guid, then BuildAllDataPacket.
bool parseRespondInspectAchievements(network::Packet& packet, uint64_t& inspected, AchievementDataBlock& out) {
    inspected = 0; out = AchievementDataBlock{};
    if (!packet.hasRemaining(1)) return false;
    inspected = packet.readPackedGuid();
    return parseAllAchievementData(packet, out);
}

// AC-layout: SMSG_ITEM_NAME_QUERY_RESPONSE AzerothCore 4e80596 WorldSession::HandleItemNameQueryOpcode: itemid,
// Name, InventoryType.
bool parseItemNameQueryResponse(network::Packet& packet, ItemNameQueryData& out) {
    out = ItemNameQueryData{};
    if (!packet.hasRemaining(4)) return false;
    out.itemId = packet.readUInt32();
    out.name = packet.readString();
    if (packet.hasRemaining(4)) out.inventoryType = packet.readUInt32();
    return true;
}

static void readRefundCosts(network::Packet& packet, ItemRefundData& out) {
    out.money = packet.readUInt32(); out.honor = packet.readUInt32(); out.arena = packet.readUInt32();
    // Five cost slots, id and count together (MAX_ITEM_EXTENDED_COST_REQUIREMENTS).
    for (auto& slot : out.items) {
        if (!packet.hasRemaining(8)) return;
        slot.first = packet.readUInt32(); slot.second = packet.readUInt32();
    }
}
// AC-layout: SMSG_ITEM_REFUND_INFO_RESPONSE AzerothCore 4e80596 Player::SendRefundInfo: guid, paid money, honor,
// arena, 5 x (reqitem, reqitemcount), uint32 0, played time since the purchase.
bool parseItemRefundInfoResponse(network::Packet& packet, ItemRefundData& out) {
    out = ItemRefundData{};
    if (!packet.hasRemaining(8 + 4 * 3)) return false;
    out.itemGuid = packet.readUInt64();
    readRefundCosts(packet, out);
    if (packet.hasRemaining(8)) { packet.readUInt32(); out.playedSincePurchase = packet.readUInt32(); }
    return true;
}
// AC-layout: SMSG_ITEM_REFUND_RESULT AzerothCore 4e80596 Player::RefundItem: guid, uint32 0 or the error (10), and
// on success the refunded money, honor, arena and 5 x (reqitem, reqitemcount).
bool parseItemRefundResult(network::Packet& packet, ItemRefundData& out) {
    out = ItemRefundData{};
    if (!packet.hasRemaining(12)) return false;
    out.itemGuid = packet.readUInt64();
    out.result = packet.readUInt32();
    if (out.result == 0 && packet.hasRemaining(12)) readRefundCosts(packet, out);
    return true;
}
// AC-layout: SMSG_SEND_MAIL_RESULT AzerothCore 4e80596 Player::SendMailResult: mailId, mailAction, mailError, then
// equipError if mailError is MAIL_ERR_EQUIP_ERROR, else item_guid and item_count if mailAction is MAIL_ITEM_TAKEN.
bool parseSendMailResult(network::Packet& packet, SendMailResultData& out) {
    out = SendMailResultData{};
    if (!packet.hasRemaining(12)) return false;
    out.mailId = packet.readUInt32(); out.action = packet.readUInt32(); out.error = packet.readUInt32();
    constexpr uint32_t kMailErrEquipError = 1, kMailItemTaken = 2;
    if (out.error == kMailErrEquipError) { if (packet.hasRemaining(4)) out.equipError = packet.readUInt32(); }
    else if (out.action == kMailItemTaken && packet.hasRemaining(8)) { out.itemGuidLow = packet.readUInt32(); out.itemCount = packet.readUInt32(); }
    return true;
}
// AC-layout: SMSG_ITEM_TEXT_QUERY_RESPONSE AzerothCore 4e80596 WorldSession::HandleItemTextQuery: uint8 0, itemGuid,
// text; or uint8 1 when the item is not found.
bool parseItemTextQueryResponse(network::Packet& packet, ItemTextQueryData& out) {
    out = ItemTextQueryData{};
    if (!packet.hasRemaining(1)) return false;
    if (packet.readUInt8() != 0) return true;
    if (!packet.hasRemaining(8)) return false;
    out.hasText = true; out.itemGuid = packet.readUInt64(); out.text = packet.readString();
    return true;
}

// AC-layout: SMSG_AUCTION_OWNER_NOTIFICATION AzerothCore 4e80596 WorldSession::SendAuctionOwnerNotification:
// Id, bid, uint32 0, uint64 0, item_template, uint32 0, float 0. The fields after the item are read when present.
bool parseAuctionOwnerNotification(network::Packet& packet, AuctionOwnerNotificationData& out) {
    out = AuctionOwnerNotificationData{};
    if (!packet.hasRemaining(24)) return false;
    out.auctionId = packet.readUInt32(); out.bid = packet.readUInt32(); out.unk = packet.readUInt32();
    out.unkGuid = packet.readUInt64(); out.itemEntry = packet.readUInt32();
    if (packet.hasRemaining(4)) out.unk2 = packet.readUInt32();
    if (packet.hasRemaining(4)) out.unkTime = packet.readFloat();
    return true;
}

// AC-layout: SMSG_AUCTION_BIDDER_NOTIFICATION AzerothCore 4e80596 WorldSession::SendAuctionBidderNotification:
// location, auctionId, bidder, bidSum, diff, item_template, uint32 0.
bool parseAuctionBidderNotification(network::Packet& packet, AuctionBidderNotificationData& out) {
    out = AuctionBidderNotificationData{};
    if (!packet.hasRemaining(32)) return false;
    out.location = packet.readUInt32(); out.auctionId = packet.readUInt32(); out.bidder = packet.readUInt64();
    out.bidSum = packet.readUInt32(); out.diff = packet.readUInt32(); out.itemEntry = packet.readUInt32();
    out.randomProperty = static_cast<int32_t>(packet.readUInt32());
    return true;
}

} // namespace game
} // namespace wowee
