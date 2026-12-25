#pragma once
#include "game/local_lfg_director.hpp"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace wowee::game {

// The Dungeon Finder's server packets, byte for byte as AzerothCore
// 4e80596 LFGHandler.cpp writes them (WorldSession::SendLfg*). The host builds
// the payload for each recipient and the client feeds it to the same opcode
// handlers a real server reaches, so the finder's interface is the one the
// client already has.
enum class LocalLfgPacket : uint8_t {
    JoinResult = 1, UpdatePlayer, UpdateParty, RoleChosen, RoleCheckUpdate, QueueStatus,
    ProposalUpdate, BootProposalUpdate, PlayerReward, TeleportDenied, OfferContinue, PlayerInfo,
    UpdateLfgList, // 4.1898 SMSG_UPDATE_LFG_LIST (local_raid_browser.hpp)
    PartyInfo, UpdateSearch, // P20 LAN268 SMSG_LFG_PARTY_INFO, SMSG_LFG_UPDATE_SEARCH
};
inline bool validLocalLfgPacket(uint8_t kind) { return kind >= 1 && kind <= uint8_t(LocalLfgPacket::UpdateSearch); }

// LfgUpdateType (LFG.h).
inline constexpr uint8_t kLocalLfgUpdateDefault = 0, kLocalLfgUpdateLeaderUnk1 = 1, kLocalLfgUpdateRoleCheckAborted = 4,
    kLocalLfgUpdateJoinQueue = 5, kLocalLfgUpdateRoleCheckFailed = 6, kLocalLfgUpdateRemovedFromQueue = 7,
    kLocalLfgUpdateProposalFailed = 8, kLocalLfgUpdateProposalDeclined = 9, kLocalLfgUpdateGroupFound = 10,
    kLocalLfgUpdateAddedToQueue = 12, kLocalLfgUpdateProposalBegin = 13, kLocalLfgUpdateStatus = 14,
    kLocalLfgUpdateGroupMemberOffline = 15;

struct LocalLfgPacketWriter {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v) { bytes.push_back(v); }
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(v >> (8 * i))); }
    void i32(int32_t v) { u32(uint32_t(v)); }
    void u64(uint64_t v) { for (int i = 0; i < 8; ++i) bytes.push_back(uint8_t(v >> (8 * i))); }
    void str(const std::string& s) { bytes.insert(bytes.end(), s.begin(), s.end()); bytes.push_back(0); }
};

inline uint32_t localLfgEntry(uint32_t dungeon) {
    const auto* d = localLfgDungeon(dungeon);
    return d ? d->entry() : dungeon;
}

// SMSG_LFG_UPDATE_PLAYER.
inline std::vector<uint8_t> localLfgUpdatePlayer(uint8_t type, LocalLfgState state, const LocalLfgDungeons& dungeons,
                                                 const std::string& comment) {
    bool queued = false;
    if (type == kLocalLfgUpdateJoinQueue || type == kLocalLfgUpdateAddedToQueue) queued = true;
    else if (type == kLocalLfgUpdateStatus) queued = state == LocalLfgState::Queued;
    LocalLfgPacketWriter w;
    w.u8(type);
    w.u8(!dungeons.empty());
    if (!dungeons.empty()) {
        w.u8(queued); w.u8(0); w.u8(0);
        w.u8(uint8_t(dungeons.size()));
        for (const auto d : dungeons) w.u32(d);
        w.str(comment);
    }
    return w.bytes;
}
// SMSG_LFG_UPDATE_PARTY.
inline std::vector<uint8_t> localLfgUpdateParty(uint8_t type, LocalLfgState state, const LocalLfgDungeons& dungeons,
                                                const std::string& comment) {
    bool join = false, queued = false;
    if (type == kLocalLfgUpdateAddedToQueue) { queued = true; join = true; }
    else if (type == kLocalLfgUpdateProposalBegin) join = true;
    else if (type == kLocalLfgUpdateStatus) {
        join = state != LocalLfgState::RoleCheck && state != LocalLfgState::None;
        queued = state == LocalLfgState::Queued;
    }
    LocalLfgPacketWriter w;
    w.u8(type);
    w.u8(!dungeons.empty());
    if (!dungeons.empty()) {
        w.u8(join); w.u8(queued); w.u8(0); w.u8(0);
        for (int i = 0; i < 3; ++i) w.u8(0);
        w.u8(uint8_t(dungeons.size()));
        for (const auto d : dungeons) w.u32(d);
        w.str(comment);
    }
    return w.bytes;
}
// SMSG_LFG_ROLE_CHOSEN.
inline std::vector<uint8_t> localLfgRoleChosen(uint64_t guid, uint8_t roles) {
    LocalLfgPacketWriter w;
    w.u64(guid); w.u8(roles > 0); w.u32(roles);
    return w.bytes;
}
// SMSG_LFG_ROLE_CHECK_UPDATE: the leader first, then the others in guid order.
template<class Level>
inline std::vector<uint8_t> localLfgRoleCheckUpdate(const LocalLfgRoleCheck& check, Level level) {
    LocalLfgDungeons dungeons;
    if (check.randomDungeon) dungeons.insert(check.randomDungeon);
    else dungeons = check.dungeons;
    LocalLfgPacketWriter w;
    w.u32(uint32_t(check.state));
    w.u8(check.state == LocalLfgRoleCheckState::Initialiting);
    w.u8(uint8_t(dungeons.size()));
    for (const auto d : dungeons) w.u32(localLfgEntry(d));
    w.u8(uint8_t(check.roles.size()));
    if (!check.roles.empty()) {
        const auto lead = check.roles.find(check.leader);
        const uint8_t leaderRoles = lead == check.roles.end() ? 0 : lead->second;
        w.u64(check.leader); w.u8(leaderRoles > 0); w.u32(leaderRoles); w.u8(level(check.leader));
        for (const auto& [guid, roles] : check.roles) {
            if (guid == check.leader) continue;
            w.u64(guid); w.u8(roles > 0); w.u32(roles); w.u8(level(guid));
        }
    }
    return w.bytes;
}
// P20 LAN268 SMSG_LFG_PARTY_INFO (WorldSession::HandleLfgPartyLockInfoRequestOpcode): BuildPartyLockDungeonBlock of the
// other members' locks - uint8 members, per member its guid, uint32 count and (dungeon entry, lock status) pairs.
inline std::vector<uint8_t> localLfgPartyInfo(const std::map<uint64_t, std::map<uint32_t, uint32_t>>& lockMap) {
    LocalLfgPacketWriter w;
    w.u8(uint8_t(lockMap.size()));
    for (const auto& [guid, locks] : lockMap) {
        w.u64(guid); w.u32(uint32_t(locks.size()));
        for (const auto& [dungeon, status] : locks) { w.u32(localLfgEntry(dungeon)); w.u32(status); }
    }
    return w.bytes;
}
// SMSG_LFG_JOIN_RESULT with BuildPartyLockDungeonBlock.
inline std::vector<uint8_t> localLfgJoinResult(uint8_t result, uint8_t roleCheckState,
                                               const std::map<uint64_t, std::map<uint32_t, uint32_t>>& lockMap) {
    LocalLfgPacketWriter w;
    w.u32(result); w.u32(roleCheckState);
    if (!lockMap.empty()) {
        w.u8(uint8_t(lockMap.size()));
        for (const auto& [guid, locks] : lockMap) {
            w.u64(guid);
            w.u32(uint32_t(locks.size()));
            for (const auto& [dungeon, status] : locks) { w.u32(localLfgEntry(dungeon)); w.u32(status); }
        }
    }
    return w.bytes;
}
struct LocalLfgQueueStatus {
    uint32_t dungeon = 0;
    int32_t waitAvg = -1, wait = -1, waitTank = -1, waitHealer = -1, waitDps = -1;
    uint8_t tanks = 0, healers = 0, dps = 0;
    uint32_t queuedSeconds = 0;
};
// SMSG_LFG_QUEUE_STATUS.
inline std::vector<uint8_t> localLfgQueueStatus(const LocalLfgQueueStatus& q) {
    LocalLfgPacketWriter w;
    w.u32(q.dungeon); w.i32(q.waitAvg); w.i32(q.wait); w.i32(q.waitTank); w.i32(q.waitHealer); w.i32(q.waitDps);
    w.u8(q.tanks); w.u8(q.healers); w.u8(q.dps); w.u32(q.queuedSeconds);
    return w.bytes;
}
// SMSG_LFG_PROPOSAL_UPDATE for `self`: tanks, healers, damage.
inline std::vector<uint8_t> localLfgProposalUpdate(const LocalLfgProposal& proposal, uint64_t self,
                                                   const LocalLfgDungeons& selfSelected) {
    const auto me = proposal.players.find(self);
    const uint64_t gguid = me == proposal.players.end() ? 0 : me->second.group;
    const bool silent = !proposal.isNew && gguid == proposal.group;
    uint32_t dungeon = proposal.dungeon;
    // Show the random dungeon if the player chose one and this is no LFG group.
    if (!silent && !selfSelected.empty() && !selfSelected.count(proposal.dungeon)) dungeon = *selfSelected.begin();
    LocalLfgPacketWriter w;
    w.u32(localLfgEntry(dungeon));
    w.u8(uint8_t(proposal.state));
    w.u32(proposal.id);
    w.u32(proposal.encounters);
    w.u8(silent);
    w.u8(uint8_t(proposal.players.size()));
    std::vector<uint64_t> tanks, healers, dps;
    for (const auto& [guid, p] : proposal.players) {
        if (p.role & kLocalLfgRoleTank) tanks.push_back(guid);
        else if (p.role & kLocalLfgRoleHealer) healers.push_back(guid);
        else dps.push_back(guid);
    }
    tanks.insert(tanks.end(), healers.begin(), healers.end());
    tanks.insert(tanks.end(), dps.begin(), dps.end());
    for (const auto guid : tanks) {
        const auto& p = proposal.players.at(guid);
        w.u32(p.role);
        w.u8(guid == self);
        if (!p.group) { w.u8(0); w.u8(0); }
        else { w.u8(p.group == proposal.group); w.u8(p.group == gguid); }
        w.u8(p.accept != LocalLfgAnswer::Pending);
        w.u8(p.accept == LocalLfgAnswer::Agree);
    }
    return w.bytes;
}
// SMSG_LFG_BOOT_PROPOSAL_UPDATE for `self`.
inline std::vector<uint8_t> localLfgBootProposalUpdate(const LocalLfgBoot& boot, uint64_t self, uint64_t nowMs,
                                                       const std::string& reason) {
    const auto mine = boot.votes.find(self);
    const LocalLfgAnswer vote = mine == boot.votes.end() ? LocalLfgAnswer::Pending : mine->second;
    uint32_t votes = 0, agree = 0;
    for (const auto& v : boot.votes) {
        if (v.second == LocalLfgAnswer::Pending) continue;
        ++votes;
        if (v.second == LocalLfgAnswer::Agree) ++agree;
    }
    LocalLfgPacketWriter w;
    w.u8(boot.inProgress);
    w.u8(vote != LocalLfgAnswer::Pending);
    w.u8(vote == LocalLfgAnswer::Agree);
    w.u64(boot.victim);
    w.u32(votes); w.u32(agree);
    w.u32(boot.cancelMs > nowMs ? uint32_t((boot.cancelMs - nowMs) / 1000) : 0);
    w.u32(kLocalLfgKickVotesNeeded);
    w.str(reason);
    return w.bytes;
}
struct LocalLfgRewardItem { uint32_t item = 0, display = 0, count = 0; };
struct LocalLfgQuestReward {
    uint32_t money = 0, xp = 0;
    std::vector<LocalLfgRewardItem> items{};
};
// SMSG_LFG_PLAYER_REWARD.
inline std::vector<uint8_t> localLfgPlayerReward(uint32_t randomEntry, uint32_t dungeonEntry, bool done,
                                                 const LocalLfgQuestReward& q) {
    LocalLfgPacketWriter w;
    w.u32(randomEntry); w.u32(dungeonEntry); w.u8(done);
    w.u32(1); w.u32(q.money); w.u32(q.xp); w.u32(0); w.u32(0);
    w.u8(uint8_t(q.items.size()));
    for (const auto& i : q.items) { w.u32(i.item); w.u32(i.display); w.u32(i.count); }
    return w.bytes;
}
// SMSG_LFG_TELEPORT_DENIED / SMSG_LFG_OFFER_CONTINUE.
inline std::vector<uint8_t> localLfgTeleportDenied(uint8_t error) { LocalLfgPacketWriter w; w.u32(error); return w.bytes; }
inline std::vector<uint8_t> localLfgOfferContinue(uint32_t dungeonEntry) { LocalLfgPacketWriter w; w.u32(dungeonEntry); return w.bytes; }

struct LocalLfgRandomInfo {
    uint32_t entry = 0;
    bool done = false;
    bool hasQuest = false;
    LocalLfgQuestReward reward{};
};
// SMSG_LFG_PLAYER_INFO: the random and seasonal dungeons with their reward, then the locks.
inline std::vector<uint8_t> localLfgPlayerInfo(const std::vector<LocalLfgRandomInfo>& randoms,
                                               const std::map<uint32_t, uint32_t>& locks) {
    LocalLfgPacketWriter w;
    w.u8(uint8_t(randoms.size()));
    for (const auto& r : randoms) {
        w.u32(r.entry);
        if (r.hasQuest) {
            w.u8(r.done); w.u32(r.reward.money); w.u32(r.reward.xp); w.u32(0); w.u32(0);
            w.u8(uint8_t(r.reward.items.size()));
            for (const auto& i : r.reward.items) { w.u32(i.item); w.u32(i.display); w.u32(i.count); }
        } else { w.u8(0); w.u32(0); w.u32(0); w.u32(0); w.u32(0); w.u8(0); }
    }
    w.u32(uint32_t(locks.size()));
    for (const auto& [dungeon, status] : locks) { w.u32(localLfgEntry(dungeon)); w.u32(status); }
    return w.bytes;
}

// GetRandomAndSeasonalDungeons: entries (id + type << 24).
template<class SeasonActive>
inline LocalLfgDungeons localLfgRandomAndSeasonal(uint32_t level, uint32_t expansion, SeasonActive seasonActive) {
    LocalLfgDungeons out;
    for (const auto& d : kLocalLfgDungeons)
        if ((d.type == kLocalLfgTypeRandom || (d.seasonal && seasonActive(d.id))) && d.expansion <= expansion &&
            d.minLevel <= level && level <= d.maxLevel)
            out.insert(d.entry());
    return out;
}

} // namespace wowee::game
