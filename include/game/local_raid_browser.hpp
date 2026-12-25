#pragma once
#include "game/local_lfg_packets.hpp"
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace wowee::game {
// LFGMgr's raid browser, as AzerothCore 4e80596 hosts it. A CMSG_LFG_JOIN of raids alone is no queue: the
// player (or a party's leader, for the party) is listed in RaidBrowserStore[team][dungeon] with roles and comment
// (JoinRaidBrowser), the state is LFG_STATE_RAIDBROWSER and the answer is SMSG_LFG_JOIN_RESULT plus
// SMSG_LFG_UPDATE_PLAYER / _PARTY JOIN_RAIDBROWSER (SendRaidBrowserJoinedPacket). CMSG_SEARCH_LFG_JOIN adds a searcher
// and answers with the dungeon's cached SMSG_UPDATE_LFG_LIST (SendRaidBrowserCachedList, an empty list without one);
// every five seconds UpdateRaidBrowser rebuilds each team's lists from the listed characters (RBInternalInfo) and the
// searchers of a dungeon get it. LeaveLfg in that state leaves the browser (LEAVE_RAIDBROWSER).
inline constexpr uint8_t kLocalLfgUpdateLeaveRaidBrowser = 2, kLocalLfgUpdateJoinRaidBrowser = 3; // LfgUpdateType
// LfgUpdateFlag (LFGMgr.h).
inline constexpr uint32_t kLocalLfgFlagCharacterInfo = 0x01, kLocalLfgFlagComment = 0x02, kLocalLfgFlagGroupLeader = 0x04,
    kLocalLfgFlagGroupGuid = 0x08, kLocalLfgFlagRoles = 0x10, kLocalLfgFlagArea = 0x20, kLocalLfgFlagStatus = 0x40,
    kLocalLfgFlagBinded = 0x80;
inline constexpr uint32_t kLocalRaidBrowserUpdateMs = 5000;      // m_raidBrowserUpdateTimer
inline constexpr size_t kLocalRaidBrowserCommentMax = 64;          // JoinRaidBrowser: the 3.3.5a client's limit
// The realm's packet records ride one LAN datagram (lfgSend's 1300 bytes); a list that would not fit lists the
// characters that do, in guid order.
inline constexpr size_t kLocalRaidBrowserListMax = 1300;

struct LocalRaidBrowserEntry { uint8_t roles = 0; std::string comment; };   // RBEntryInfo
struct LocalRaidBrowserInfo {                                                 // RBInternalInfo
    uint64_t guid = 0; std::string comment; bool isGroupLeader = false; uint64_t groupGuid = 0; uint8_t roles = 0;
    uint32_t encounterMask = 0; uint64_t instanceGuid = 0;
    uint8_t online = 1, level = 0, classId = 0, race = 0; float avgItemLevel = 0;
    uint8_t talents[3] = {0, 0, 0};
    uint32_t area = 0, armor = 0, spellDamage = 0, spellHeal = 0, critMelee = 0, critRanged = 0, critSpell = 0;
    float mp5 = 0, mp5combat = 0;
    uint32_t attackPower = 0, agility = 0, health = 0, mana = 0, defenseSkill = 0;
    uint32_t dodge = 0, block = 0, parry = 0, haste = 0, expertise = 0;
};

namespace detail {
inline void lfgF32(LocalLfgPacketWriter& w, float f) { uint32_t u; static_assert(sizeof u == sizeof f); std::memcpy(&u, &f, 4); w.u32(u); }
}
// LFGMgr::RBPacketAppendGroup.
inline void localRaidBrowserAppendGroup(LocalLfgPacketWriter& w, const LocalRaidBrowserInfo& i) {
    w.u64(i.groupGuid);
    w.u32(kLocalLfgFlagComment | kLocalLfgFlagRoles | kLocalLfgFlagBinded);
    w.str(i.comment);
    for (int j = 0; j < 3; ++j) w.u8(0);
    w.u64(i.instanceGuid); w.u32(i.encounterMask);
}
// LFGMgr::RBPacketAppendPlayer.
inline void localRaidBrowserAppendPlayer(LocalLfgPacketWriter& w, const LocalRaidBrowserInfo& i) {
    w.u64(i.guid);
    const uint32_t flags = kLocalLfgFlagCharacterInfo | kLocalLfgFlagRoles | kLocalLfgFlagComment |
        (i.groupGuid ? kLocalLfgFlagGroupGuid : kLocalLfgFlagBinded) | (i.isGroupLeader ? kLocalLfgFlagGroupLeader : 0u) |
        (!i.groupGuid || i.isGroupLeader ? kLocalLfgFlagArea : 0u);
    w.u32(flags);
    w.u8(i.level); w.u8(i.classId); w.u8(i.race); w.u8(i.talents[0]); w.u8(i.talents[1]); w.u8(i.talents[2]);
    w.u32(i.armor); w.u32(i.spellDamage); w.u32(i.spellHeal); w.u32(i.critMelee); w.u32(i.critRanged); w.u32(i.critSpell);
    detail::lfgF32(w, i.mp5); detail::lfgF32(w, i.mp5combat);
    w.u32(i.attackPower); w.u32(i.agility); w.u32(i.health); w.u32(i.mana);
    w.u32(i.online);                       // talent points, used as the online marker
    detail::lfgF32(w, i.avgItemLevel);
    w.u32(i.defenseSkill); w.u32(i.dodge); w.u32(i.block); w.u32(i.parry); w.u32(i.haste); w.u32(i.expertise);
    w.str(i.groupGuid ? std::string() : i.comment);
    if (flags & kLocalLfgFlagGroupLeader) w.u8(1);                       // isLFM
    if (flags & kLocalLfgFlagGroupGuid) w.u64(i.groupGuid);
    w.u8(i.groupGuid ? (i.isGroupLeader ? kLocalLfgRoleLeader : 0) : i.roles);
    if (flags & kLocalLfgFlagArea) w.u32(i.area);
    if (!(flags & kLocalLfgFlagBinded)) return;
    w.u64(i.instanceGuid); w.u32(i.encounterMask);
}
// SMSG_UPDATE_LFG_LIST, LFGMgr::RBPacketBuildFull (LFG_TYPE_RAID, the dungeon, 0 = the full list).
inline std::vector<uint8_t> localRaidBrowserFullList(uint32_t dungeonId, const std::map<uint64_t, LocalRaidBrowserInfo>& infos,
                                                     size_t maxBytes = kLocalRaidBrowserListMax) {
    LocalLfgPacketWriter groups, players;
    uint32_t groupCount = 0, playerCount = 0;
    constexpr size_t kHeader = 4 + 4 + 1 + 4 + 4 + 4 + 4;
    for (const auto& [guid, info] : infos) {
        LocalLfgPacketWriter g, p;
        if (info.isGroupLeader) localRaidBrowserAppendGroup(g, info);
        localRaidBrowserAppendPlayer(p, info);
        if (kHeader + groups.bytes.size() + players.bytes.size() + g.bytes.size() + p.bytes.size() > maxBytes) break;
        if (info.isGroupLeader) { ++groupCount; groups.bytes.insert(groups.bytes.end(), g.bytes.begin(), g.bytes.end()); }
        ++playerCount; players.bytes.insert(players.bytes.end(), p.bytes.begin(), p.bytes.end());
    }
    LocalLfgPacketWriter w;
    w.u32(kLocalLfgTypeRaid); w.u32(dungeonId); w.u8(0);
    w.u32(groupCount); w.u32(0); w.bytes.insert(w.bytes.end(), groups.bytes.begin(), groups.bytes.end());
    w.u32(playerCount); w.u32(0); w.bytes.insert(w.bytes.end(), players.bytes.begin(), players.bytes.end());
    return w.bytes;
}
} // namespace wowee::game
