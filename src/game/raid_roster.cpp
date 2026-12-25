#include "game/raid_roster.hpp"

namespace wowee {
namespace game {

const char* RaidRoster::classFile(uint8_t classId) {
    static constexpr const char* kFiles[] = {"", "WARRIOR", "PALADIN", "HUNTER", "ROGUE", "PRIEST",
                                             "DEATHKNIGHT", "SHAMAN", "MAGE", "WARLOCK", "", "DRUID"};
    return classId < 12 ? kFiles[classId] : "";
}

const GroupMember* RaidRoster::member(int index) const {
    if (index < 1 || index > size()) return nullptr;
    return &group_.members[static_cast<size_t>(index - 1)];
}

bool RaidRoster::row(int index, Row& out) const {
    const GroupMember* m = member(index);
    if (!m) return false;
    out = {};
    out.name = m->name;
    out.rank = m->guid == group_.leaderGuid ? 2 : (m->flags & kAssistant) ? 1 : 0;
    out.subgroup = m->subGroup + 1;
    out.level = m->level;
    out.online = m->isOnline != 0;
    out.dead = m->isOnline && m->curHealth == 0 && m->maxHealth != 0;
    out.masterLooter = group_.looterGuid != 0 && group_.looterGuid == m->guid;
    out.role = (m->flags & kMainTank) ? "MAINTANK" : (m->flags & kMainAssist) ? "MAINASSIST" : nullptr;
    return true;
}

int RaidRoster::subgroupCount(int subgroup) const {
    int n = 0;
    for (const auto& m : group_.members) n += (m.subGroup + 1) == subgroup;
    return n;
}

bool RaidRoster::canRearrange(uint64_t who) const {
    if (who == group_.leaderGuid) return true;
    for (const auto& m : group_.members)
        if (m.guid == who) return (m.flags & kAssistant) != 0;
    return false;
}

bool RaidRoster::canMove(uint64_t who, int index, int subgroup) const {
    const GroupMember* m = member(index);
    if (!m || subgroup < 1 || subgroup > kSubgroups || !canRearrange(who)) return false;
    if (m->subGroup + 1 == subgroup) return false;   // already there
    return subgroupCount(subgroup) < kGroupSize;
}

bool RaidRoster::canSwap(uint64_t who, int a, int b) const {
    const GroupMember* ma = member(a);
    const GroupMember* mb = member(b);
    return ma && mb && ma != mb && groupIsRaid(group_.groupType) && canRearrange(who);
}

} // namespace game
} // namespace wowee
