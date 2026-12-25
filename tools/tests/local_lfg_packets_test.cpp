#include "game/local_lfg_packets.hpp"
#include "game/local_raid_browser.hpp"
#include <cassert>
#include <cstdio>

using namespace wowee::game;

namespace {
uint32_t u32At(const std::vector<uint8_t>& b, size_t at) {
    return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24;
}
uint64_t u64At(const std::vector<uint8_t>& b, size_t at) { return uint64_t(u32At(b, at)) | uint64_t(u32At(b, at + 4)) << 32; }
} // namespace

int main() {
    // SMSG_LFG_UPDATE_PLAYER: type, extra, queued, 0, 0, count, ids, comment.
    auto p = localLfgUpdatePlayer(kLocalLfgUpdateJoinQueue, LocalLfgState::Queued, {261}, "");
    assert(p.size() == 2 + 3 + 1 + 4 + 1 && p[0] == 5 && p[1] == 1 && p[2] == 1 && p[5] == 1 && u32At(p, 6) == 261 && p[10] == 0);
    p = localLfgUpdatePlayer(kLocalLfgUpdateRemovedFromQueue, LocalLfgState::None, {}, "");
    assert(p.size() == 2 && p[0] == 7 && p[1] == 0);
    p = localLfgUpdatePlayer(kLocalLfgUpdateStatus, LocalLfgState::Proposal, {6}, "x");
    assert(p[2] == 0 && p.size() == 2 + 3 + 1 + 4 + 2);
    // SMSG_LFG_UPDATE_PARTY: join and queued, then five zero bytes.
    p = localLfgUpdateParty(kLocalLfgUpdateAddedToQueue, LocalLfgState::Queued, {6, 8}, "");
    assert(p.size() == 2 + 7 + 1 + 8 + 1 && p[2] == 1 && p[3] == 1 && p[9] == 2 && u32At(p, 10) == 6 && u32At(p, 14) == 8);
    p = localLfgUpdateParty(kLocalLfgUpdateStatus, LocalLfgState::RoleCheck, {6}, "");
    assert(p[2] == 0 && p[3] == 0);
    p = localLfgUpdateParty(kLocalLfgUpdateProposalBegin, LocalLfgState::Proposal, {6}, "");
    assert(p[2] == 1 && p[3] == 0);

    // SMSG_LFG_ROLE_CHECK_UPDATE: the random entry, the leader first.
    LocalLfgRoleCheck check;
    check.leader = 20; check.randomDungeon = 261; check.dungeons = {251, 253};
    check.roles = {{10, kLocalLfgRoleHealer}, {20, kLocalLfgRoleTank | kLocalLfgRoleLeader}, {30, 0}};
    p = localLfgRoleCheckUpdate(check, [](uint64_t g) { return uint8_t(g + 50); });
    assert(u32At(p, 0) == uint32_t(LocalLfgRoleCheckState::Initialiting) && p[4] == 1 && p[5] == 1);
    assert(u32At(p, 6) == localLfgDungeon(261)->entry() && p[10] == 3);
    assert(u64At(p, 11) == 20 && p[19] == 1 && u32At(p, 20) == 3 && p[24] == 70);
    assert(u64At(p, 25) == 10 && u64At(p, 39) == 30 && p[47] == 0 && p.size() == 11 + 3 * 14);

    // SMSG_LFG_JOIN_RESULT with the party lock block.
    p = localLfgJoinResult(kLocalLfgJoinPartyNotMeetReqs, 0, {{7, {{6, kLocalLfgLockTooHighLevel}}}});
    assert(u32At(p, 0) == 6 && u32At(p, 4) == 0 && p[8] == 1 && u64At(p, 9) == 7 && u32At(p, 17) == 1);
    assert(u32At(p, 21) == localLfgDungeon(6)->entry() && u32At(p, 25) == 3 && p.size() == 29);
    assert(localLfgJoinResult(0, 0, {}).size() == 8);

    // SMSG_LFG_QUEUE_STATUS.
    LocalLfgQueueStatus q;
    q.dungeon = 261; q.waitAvg = 300; q.tanks = 1; q.queuedSeconds = 42;
    p = localLfgQueueStatus(q);
    assert(p.size() == 31 && u32At(p, 0) == 261 && u32At(p, 4) == 300 && u32At(p, 8) == 0xFFFFFFFFu && p[24] == 1 && u32At(p, 27) == 42);

    // SMSG_LFG_PROPOSAL_UPDATE: tank, healer, damage; the random entry for a random queue.
    LocalLfgProposal prop;
    prop.id = 9; prop.dungeon = 251; prop.isNew = true;
    prop.players[3] = {kLocalLfgRoleDamage, 0, LocalLfgAnswer::Agree};
    prop.players[4] = {kLocalLfgRoleTank, 0, LocalLfgAnswer::Pending};
    prop.players[5] = {kLocalLfgRoleHealer, 0, LocalLfgAnswer::Deny};
    p = localLfgProposalUpdate(prop, 3, {261});
    assert(u32At(p, 0) == localLfgDungeon(261)->entry() && p[4] == 0 && u32At(p, 5) == 9 && p[13] == 0 && p[14] == 3);
    assert(u32At(p, 15) == kLocalLfgRoleTank && p[19] == 0 && p[22] == 0);           // the tank first, pending
    assert(u32At(p, 24) == kLocalLfgRoleHealer && p[31] == 1 && p[32] == 0);         // answered no
    assert(u32At(p, 33) == kLocalLfgRoleDamage && p[37] == 1 && p[40] == 1 && p[41] == 1 && p.size() == 42);
    p = localLfgProposalUpdate(prop, 3, {251});
    assert(u32At(p, 0) == localLfgDungeon(251)->entry());

    // SMSG_LFG_BOOT_PROPOSAL_UPDATE.
    LocalLfgBoot boot;
    boot.inProgress = true; boot.victim = 5; boot.cancelMs = 120000;
    boot.votes = {{1, LocalLfgAnswer::Agree}, {2, LocalLfgAnswer::Pending}, {5, LocalLfgAnswer::Deny}};
    p = localLfgBootProposalUpdate(boot, 2, 30000, "afk");
    assert(p[0] == 1 && p[1] == 0 && p[2] == 0 && u64At(p, 3) == 5 && u32At(p, 11) == 2 && u32At(p, 15) == 1);
    assert(u32At(p, 19) == 90 && u32At(p, 23) == 3 && p[27] == 'a' && p.back() == 0 && p.size() == 31);

    // SMSG_LFG_PLAYER_REWARD and SMSG_LFG_PLAYER_INFO.
    LocalLfgQuestReward r; r.money = 100; r.xp = 2000; r.items = {{47241, 1, 2}};
    p = localLfgPlayerReward(localLfgDungeon(261)->entry(), localLfgDungeon(251)->entry(), false, r);
    assert(p.size() == 4 + 4 + 1 + 20 + 1 + 12 && u32At(p, 9) == 1 && u32At(p, 13) == 100 && p[29] == 1 && u32At(p, 30) == 47241);
    LocalLfgRandomInfo info; info.entry = localLfgDungeon(261)->entry(); info.hasQuest = true; info.reward = r;
    p = localLfgPlayerInfo({info, LocalLfgRandomInfo{localLfgDungeon(262)->entry()}}, {{6, 3}});
    assert(p[0] == 2 && u32At(p, 1) == info.entry && p[5] == 0 && u32At(p, 6) == 100 && p[22] == 1);
    assert(u32At(p, 35) == localLfgDungeon(262)->entry() && p[39] == 0 && p[56] == 0 && u32At(p, 57) == 1);
    assert(u32At(p, 61) == localLfgDungeon(6)->entry() && u32At(p, 65) == 3 && p.size() == 69);

    // GetRandomAndSeasonalDungeons at 80: the two Lich King randoms (and a holiday boss in season).
    auto none = [](uint32_t) { return false; };
    const auto at80 = localLfgRandomAndSeasonal(80, 2, none);
    assert(at80.count(localLfgDungeon(261)->entry()) && at80.count(localLfgDungeon(262)->entry()) && at80.size() == 2);
    assert(localLfgRandomAndSeasonal(80, 2, [](uint32_t id) { return id == 285; }).size() == 3);
    assert(localLfgRandomAndSeasonal(20, 2, none) == LocalLfgDungeons{localLfgDungeon(258)->entry()});
    assert(localLfgTeleportDenied(6).size() == 4 && u32At(localLfgOfferContinue(77), 0) == 77);
    // 4.1898 SMSG_UPDATE_LFG_LIST as LFGMgr::SendRaidBrowserCachedList's empty list and RBPacketBuildFull.
    {
        const auto empty = localRaidBrowserFullList(159, {});
        assert(empty.size() == 4 + 4 + 1 + 4 + 4 + 4 + 4 && u32At(empty, 0) == kLocalLfgTypeRaid && u32At(empty, 4) == 159 && empty[8] == 0);
        std::map<uint64_t, LocalRaidBrowserInfo> infos;
        LocalRaidBrowserInfo solo; solo.guid = 7; solo.comment = "hi"; solo.roles = kLocalLfgRoleHealer; solo.level = 80; solo.area = 4395;
        LocalRaidBrowserInfo leader; leader.guid = 9; leader.isGroupLeader = true; leader.groupGuid = 0x1F00000000000003ull; leader.roles = kLocalLfgRoleLeader;
        leader.instanceGuid = (uint64_t(0x1F40) << 48) | 12; leader.encounterMask = 5; leader.comment = "lfm";
        infos[7] = solo; infos[9] = leader;
        const auto list = localRaidBrowserFullList(159, infos);
        // One group (the leader's), then two players in guid order.
        assert(u32At(list, 9) == 1 && u32At(list, 13) == 0 && u64At(list, 17) == leader.groupGuid);
        assert(u32At(list, 25) == (kLocalLfgFlagComment | kLocalLfgFlagRoles | kLocalLfgFlagBinded));
        const size_t groupEnd = 29 + 4 + 3 + 8 + 4;   // "lfm\0", three roles, instance guid, encounter mask
        assert(u64At(list, groupEnd - 12) == leader.instanceGuid && u32At(list, groupEnd - 4) == 5);
        assert(u32At(list, groupEnd) == 2 && u32At(list, groupEnd + 4) == 0 && u64At(list, groupEnd + 8) == 7);
        const uint32_t soloFlags = kLocalLfgFlagCharacterInfo | kLocalLfgFlagRoles | kLocalLfgFlagComment | kLocalLfgFlagBinded | kLocalLfgFlagArea;
        assert(u32At(list, groupEnd + 16) == soloFlags && list[groupEnd + 20] == 80);
        // Character info is 6 bytes and 20 words; then "hi\0", the roles, the area, the (empty) bind.
        const size_t soloComment = groupEnd + 20 + 6 + 20 * 4;
        assert(u32At(list, soloComment - 4 * 6 - 4 - 4) == 1);   // talent points: the online marker
        assert(list[soloComment] == 'h' && list[soloComment + 3] == kLocalLfgRoleHealer && u32At(list, soloComment + 4) == 4395);
        const size_t leaderAt = soloComment + 8 + 12;
        const uint32_t leaderFlags = kLocalLfgFlagCharacterInfo | kLocalLfgFlagRoles | kLocalLfgFlagComment | kLocalLfgFlagGroupGuid |
                                     kLocalLfgFlagGroupLeader | kLocalLfgFlagArea;
        assert(u64At(list, leaderAt) == 9 && u32At(list, leaderAt + 8) == leaderFlags);
        const size_t leaderTail = leaderAt + 12 + 6 + 20 * 4;   // "" comment, isLFM 1, group guid, roles LEADER, area
        assert(list[leaderTail] == 0 && list[leaderTail + 1] == 1 && u64At(list, leaderTail + 2) == leader.groupGuid &&
               list[leaderTail + 10] == kLocalLfgRoleLeader && list.size() == leaderTail + 11 + 4);
        // A list that would not fit one record lists the characters that do.
        std::map<uint64_t, LocalRaidBrowserInfo> many;
        for (uint64_t g = 1; g <= 40; ++g) { LocalRaidBrowserInfo i; i.guid = g; many[g] = i; }
        const auto capped = localRaidBrowserFullList(159, many);
        assert(capped.size() <= kLocalRaidBrowserListMax && u32At(capped, 9) == 0 && u32At(capped, 17) > 0 && u32At(capped, 17) < 40);
    }
    std::puts("local_lfg_packets_test: ok");
    return 0;
}
