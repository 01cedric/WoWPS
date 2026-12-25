#pragma once

// The raid panel (Blizzard_RaidUI: GetRaidRosterInfo / SetRaidSubgroup / SwapRaidSubgroup /
// SetRaidRosterSelection / GetRaidRosterSelection), from the group list SMSG_GROUP_LIST gave.
//
// AzerothCore semantics: Group member flags MEMBER_FLAG_ASSISTANT 0x01, MAINTANK 0x02,
// MAINASSIST 0x04 (Group.h); HandleGroupChangeSubGroupOpcode ignores a move unless the sender is
// the leader or an assistant, the group number is below MAX_RAID_SUBGROUPS (8) and the target
// subgroup has a free slot (fewer than MAXGROUPSIZE, 5); HandleGroupSwapSubGroupOpcode needs a raid
// and the same rank. The panel checks the same before sending, so a refused move does not leave
// it waiting for an update that never comes.

#include "game/group_defines.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace wowee {
namespace game {

class RaidRoster {
public:
    static constexpr uint8_t kAssistant = 0x01, kMainTank = 0x02, kMainAssist = 0x04;
    static constexpr int kSubgroups = 8, kGroupSize = 5;

    struct Row {
        std::string name;
        int rank = 0;          ///< 0 member, 1 assistant, 2 leader
        int subgroup = 1;      ///< 1..8
        uint32_t level = 0;
        bool online = false, dead = false, masterLooter = false;
        const char* role = nullptr;   ///< "MAINTANK", "MAINASSIST" or nil
    };

    explicit RaidRoster(const GroupListData& group) : group_(group) {}

    /// ChrClasses file name of a class id (WARRIOR .. DRUID, DEATHKNIGHT); "" when unknown.
    static const char* classFile(uint8_t classId);

    [[nodiscard]] int size() const { return static_cast<int>(group_.members.size()); }
    /// 1-based; false out of range.
    [[nodiscard]] bool row(int index, Row& out) const;
    /// Members in a 1-based subgroup.
    [[nodiscard]] int subgroupCount(int subgroup) const;
    /// Whether `who` may rearrange the raid (leader or assistant).
    [[nodiscard]] bool canRearrange(uint64_t who) const;
    /// SetRaidSubgroup(index, group) as AzerothCore would accept it.
    [[nodiscard]] bool canMove(uint64_t who, int index, int subgroup) const;
    /// SwapRaidSubgroup(a, b) as AzerothCore would accept it.
    [[nodiscard]] bool canSwap(uint64_t who, int a, int b) const;

private:
    const GroupMember* member(int index) const;
    const GroupListData& group_;
};

/// The highlighted roster row (SetRaidRosterSelection); client-local, nothing is sent.
struct RaidRosterSelection {
    int index = 0;
};

} // namespace game
} // namespace wowee
