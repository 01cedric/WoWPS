// 4.1895 Blizzard_RaidUI (RaidFrame / RaidPullout) over game::RaidRoster: GetRaidRosterInfo's rows
// and the subgroup moves, checked against AzerothCore's HandleGroupChangeSubGroupOpcode and
// HandleGroupSwapSubGroupOpcode rules.
#include "game/raid_roster.hpp"
#include "synthetic_dbc.hpp"

using testdbc::check;
using wowee::game::GroupListData;
using wowee::game::GroupMember;
using wowee::game::RaidRoster;

int main() {
    GroupListData g;
    g.groupType = 2;   // raid
    g.leaderGuid = 1;
    g.looterGuid = 3;
    auto add = [&](uint64_t guid, const char* name, uint8_t sub, uint8_t flags, uint32_t hp, uint8_t online = 1) {
        GroupMember m; m.guid = guid; m.name = name; m.subGroup = sub; m.flags = flags; m.isOnline = online;
        m.curHealth = hp; m.maxHealth = 100; m.level = 80;
        g.members.push_back(m);
    };
    add(1, "Lead", 0, 0, 100);
    add(2, "Assist", 0, RaidRoster::kAssistant | RaidRoster::kMainTank, 100);
    add(3, "Looter", 0, 0, 0);
    add(4, "Off", 1, RaidRoster::kMainAssist, 0, 0);
    for (int i = 0; i < 5; ++i) add(10 + i, "G3", 2, 0, 100);
    RaidRoster r(g);
    RaidRoster::Row row;
    check(r.row(1, row) && row.rank == 2 && row.subgroup == 1, "the leader: rank 2, subgroup 1");
    check(r.row(2, row) && row.rank == 1 && row.role && std::string(row.role) == "MAINTANK", "an assistant main tank");
    check(r.row(3, row) && row.dead && row.masterLooter, "dead at zero health; the master looter");
    check(r.row(4, row) && !row.online && !row.dead && row.role && std::string(row.role) == "MAINASSIST",
          "offline is not dead; main assist");
    check(!r.row(0, row) && !r.row(10, row), "out of range: nil");
    check(r.subgroupCount(1) == 3 && r.subgroupCount(3) == 5, "subgroup counts");

    check(r.canMove(1, 3, 2), "the leader moves a member to a group with room");
    check(r.canMove(2, 3, 2), "an assistant may too");
    check(!r.canMove(3, 1, 2), "a plain member may not (the server ignores it)");
    check(!r.canMove(1, 3, 3), "group 3 is full (MAXGROUPSIZE 5)");
    check(!r.canMove(1, 3, 9) && !r.canMove(1, 3, 0), "groups beyond MAX_RAID_SUBGROUPS are refused");
    check(!r.canMove(1, 3, 1), "moving to the group it is in sends nothing");
    check(r.canSwap(1, 3, 5) && !r.canSwap(3, 1, 5) && !r.canSwap(1, 3, 3), "swaps: leader/assistant, two different members");
    GroupListData party = g;
    party.groupType = 0;
    check(!RaidRoster(party).canSwap(1, 3, 5), "no swap outside a raid");
    check(std::string(RaidRoster::classFile(6)) == "DEATHKNIGHT" && std::string(RaidRoster::classFile(10)).empty(),
          "class file names");
    return testdbc::finish();
}
