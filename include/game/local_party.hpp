#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>
#include <utility>

namespace wowee::game {

/// The guid prefix every playerbot carries (LocalBotDirector). High enough not to collide with a console's own saved
/// characters, and recognisable in a log.
inline constexpr uint64_t kLocalBotGuidPrefix = 0x0B07000000000000ULL;
inline constexpr bool localBotGuid(uint64_t guid) { return (guid & 0xffff000000000000ULL) == kLocalBotGuidPrefix; }
/// A guid a group may hold: a character's (48 bits) or a playerbot's.
inline constexpr bool localGroupMemberGuid(uint64_t guid) { return guid && (guid <= 0x0000ffffffffffffULL || localBotGuid(guid)); }

// Session-only membership. This does not change loot, XP, quests or instance
// bindings. LocalRealm supplies authenticated human players and its playerbots (which answer through the same
// party commands) as actors.
struct LocalPartyActor { uint64_t guid = 0; uint8_t race = 0; };
struct LocalParty {
    uint32_t id = 0;
    std::vector<uint64_t> members; // Leader first, at least two, at most five.
    // Group::SetLootMethod / SetLootThreshold: a new group's GROUP_LOOT (3) at ITEM_QUALITY_UNCOMMON; this
    // realm takes FREE_FOR_ALL 0, ROUND_ROBIN 1, GROUP_LOOT 3 and NEED_BEFORE_GREED 4; 4.1492 MASTER_LOOT 2 with
    // Group::SetMasterLooterGuid's `masterLooter` (0 under every other method).
    uint8_t lootMethod = 3, lootThreshold = 2;
    uint64_t masterLooter = 0;
    // Group::ConvertToRaid (GROUP_TYPE_RAID): up to MAXRAIDSIZE 40 in eight subgroups of MAXGROUPSIZE 5;
    // `subgroups` runs beside `members` (a party's are all 0) and `assistants` holds MEMBER_FLAG_ASSISTANT.
    bool raid = false;
    std::vector<uint8_t> subgroups;
    std::vector<uint64_t> assistants;
    // MEMBER_FLAG_MAINTANK / MAINASSIST (Group::SetGroupMemberFlag through RemoveUniqueGroupMemberFlag: one each).
    uint64_t mainTank = 0, mainAssist = 0;
    uint8_t subgroupOf(uint64_t guid) const {
        for (size_t i = 0; i < members.size() && i < subgroups.size(); ++i) if (members[i] == guid) return subgroups[i];
        return 0;
    }
    bool assistant(uint64_t guid) const { return std::find(assistants.begin(), assistants.end(), guid) != assistants.end(); }
    size_t capacity() const { return raid ? 40 : 5; }
};
inline constexpr size_t kLocalGroupMaxMembers = 40, kLocalRaidSubgroups = 8, kLocalRaidSubgroupSize = 5;
struct LocalPartyInvite {
    uint32_t id = 0, partyId = 0;
    uint64_t from = 0, to = 0;
    double expires = 0;
};
enum class LocalPartyAction { Invite, Accept, Decline, Leave, Remove, Promote, ConvertToRaid, ChangeSubGroup, SwapSubGroup, Assistant }; // 4.866 the raid's four

class LocalPartyDirector {
public:
    static constexpr size_t MaxMembers = kLocalGroupMaxMembers, MaxParties = 50, MaxInvites = 200;
    static constexpr double InviteSeconds = 30;
    const LocalParty* party(uint64_t player) const {
        for (const auto& p : parties_)
            if (std::find(p.members.begin(), p.members.end(), player) != p.members.end()) return &p;
        return nullptr;
    }
    const LocalPartyInvite* invitation(uint64_t player) const {
        for (const auto& invite : invites_) if (invite.to == player) return &invite;
        return nullptr;
    }
    const std::vector<LocalParty>& parties() const { return parties_; }
    const std::vector<LocalPartyInvite>& invitations() const { return invites_; }

    void prune(double now, const std::vector<LocalPartyActor>& online) {
        for (auto& p : parties_) {
            p.subgroups.resize(p.members.size(), 0);
            for (size_t i = p.members.size(); i-- > 0;) if (!actor(online, p.members[i])) erase(p, i);
        }
        // The first remaining member becomes leader after a disconnect/leave.
        parties_.erase(std::remove_if(parties_.begin(), parties_.end(),
            [](const auto& p) { return p.members.size() < 2; }), parties_.end());
        invites_.erase(std::remove_if(invites_.begin(), invites_.end(), [&](const auto& i) {
            const auto* p = party(i.from);
            return now >= i.expires || !actor(online, i.from) || !actor(online, i.to) || party(i.to) ||
                (p ? p->id != i.partyId || !mayInvite(*p, i.from) || p->members.size() >= p->capacity() : i.partyId != 0);
        }), invites_.end());
    }

    // 4.866 `second` the other member of SwapSubGroup; `expectedInvite` the subgroup of ChangeSubGroup, 1/0 of Assistant.
    bool execute(LocalPartyAction action, uint64_t self, uint64_t target, uint32_t expectedInvite,
                 double now, const std::vector<LocalPartyActor>& online, std::string& result, uint64_t second = 0) {
        if (unsigned(action)>unsigned(LocalPartyAction::Assistant)) { result="Invalid party action";return false; }
        prune(now, online);
        const auto reject = [&](const char* reason) { result = reason; return false; };
        const auto* source = actor(online, self);
        if (!source) return reject("Only connected players can manage a party");
        const auto* current = party(self);
        if (action == LocalPartyAction::Invite) {
            const auto* destination = actor(online, target);
            if (!target || target == self || !destination) return reject("Choose another connected player");
            if (!team(source->race) || team(source->race) != team(destination->race))
                return reject("You can only invite players of your faction");
            // WorldSession::HandleGroupInviteOpcode: the leader or a raid assistant; ERR_GROUP_FULL at the group's size.
            if (current && !mayInvite(*current, self)) return reject("Only the party leader can invite players");
            if (current && current->members.size() >= current->capacity())
                return reject(current->raid ? "The raid is full (forty players)" : "The party is full (five players)");
            if (party(target)) return reject("That player is already in a party");
            if (invitation(target)) return reject("That player already has a pending invitation");
            if (invitation(self)) return reject("Answer your current party invitation first");
            if (invites_.size() >= MaxInvites || nextInvite_ == UINT32_MAX) return reject("Party invitation limit reached");
            invites_.push_back({++nextInvite_, current ? current->id : 0, self, target, now + InviteSeconds});
            result = "Party invitation sent"; return true;
        }
        if (action == LocalPartyAction::Accept || action == LocalPartyAction::Decline) {
            const auto* pending = invitation(self);
            if (!pending || !expectedInvite || pending->id != expectedInvite)
                return reject("That party invitation has expired or changed");
            const auto invite = *pending;
            if (action == LocalPartyAction::Decline) {
                eraseInvite(invite.id); result = "Party invitation declined"; return true;
            }
            const auto* leader = actor(online, invite.from);
            if (!leader || team(leader->race) != team(source->race)) return reject("The inviter is no longer available");
            // Copy the bounded directory first: allocation failure cannot leave
            // half a group or consume an invitation that was never accepted.
            auto next = parties_;
            if (invite.partyId) {
                auto p = std::find_if(next.begin(), next.end(), [&](const auto& v) { return v.id == invite.partyId; });
                if (p == next.end() || !mayInvite(*p, invite.from) || p->members.size() >= p->capacity())
                    return reject("The party is no longer accepting this invitation");
                // Group::AddMember: a raid seats the new member in the first subgroup with room (Group::_getFreeSubGroup).
                const auto group = freeSubgroup(*p);
                if (group >= kLocalRaidSubgroups) return reject("The party is no longer accepting this invitation");
                p->subgroups.resize(p->members.size(), 0);
                p->members.push_back(self); p->subgroups.push_back(group);
            } else {
                if (next.size() >= MaxParties || nextParty_ == UINT32_MAX) return reject("Party limit reached");
                LocalParty created; created.id = nextParty_ + 1; created.members = {invite.from, self}; created.subgroups = {0, 0};
                next.push_back(std::move(created));
            }
            parties_ = std::move(next);
            if (!invite.partyId) {
                ++nextParty_;
                // Other invitations issued before the first acceptance belong
                // to this newly created party, not to a second overlapping one.
                for (auto& i : invites_) if (i.from == invite.from && !i.partyId) i.partyId = nextParty_;
            }
            eraseInvite(invite.id); prune(now, online);
            result = "Joined the party"; return true;
        }
        // Uninvite also withdraws an invitation sent by this player. It must
        // not remove another leader's invitation or accidentally create a party.
        if (action == LocalPartyAction::Remove) {
            if (const auto* pending = invitation(target); pending && pending->from == self) {
                eraseInvite(pending->id); result = "Party invitation withdrawn"; return true;
            }
        }
        if (!current) return reject("You are not in a party");
        const uint32_t id = current->id;
        auto p = std::find_if(parties_.begin(), parties_.end(), [&](const auto& v) { return v.id == id; });
        p->subgroups.resize(p->members.size(), 0);
        // WorldSession::HandleGroupRaidConvertOpcode: the leader's party becomes a raid; the members keep subgroup 0.
        if (action == LocalPartyAction::ConvertToRaid) {
            if (p->members.front() != self) return reject("You must be the party leader to convert to raid");
            if (p->raid) return reject("You are already in a raid group");
            p->raid = true; result = "Your party has been converted to a raid"; return true;
        }
        // HandleGroupChangeSubGroupOpcode / HandleGroupSwapSubGroupOpcode (leader or assistant, a raid's own members,
        // a subgroup below MAX_RAID_SUBGROUPS with room); HandleGroupAssistantLeaderOpcode (the leader only).
        if (action == LocalPartyAction::ChangeSubGroup || action == LocalPartyAction::SwapSubGroup || action == LocalPartyAction::Assistant) {
            if (!p->raid) return reject("You are not in a raid group");
            const bool leader = p->members.front() == self;
            if (action == LocalPartyAction::Assistant ? (!leader && expectedInvite < 2) : !(leader || p->assistant(self))) return reject("You don't have permission to do that");
            const auto at = std::find(p->members.begin(), p->members.end(), target);
            if (!target || at == p->members.end()) return reject("Choose a member of your raid");
            const size_t index = size_t(at - p->members.begin());
            // WorldSession::HandlePartyAssignmentOpcode rides the same command: `expectedInvite` 2 / 3 sets / clears
            // the main tank, 4 / 5 the main assist; the leader or an assistant may.
            if (action == LocalPartyAction::Assistant && expectedInvite >= 2) {
                if (!(leader || p->assistant(self)) || expectedInvite > 5) return reject("You don't have permission to do that");
                auto& slot = expectedInvite <= 3 ? p->mainTank : p->mainAssist;
                if (expectedInvite == 2 || expectedInvite == 4) slot = target; else if (slot == target) slot = 0;
                result = expectedInvite <= 3 ? "Main tank changed" : "Main assist changed"; return true;
            }
            if (action == LocalPartyAction::Assistant) {
                if (target == self) return reject("Choose another member of your raid");
                std::erase(p->assistants, target);
                if (expectedInvite) p->assistants.push_back(target);
                result = expectedInvite ? "Raid assistant promoted" : "Raid assistant demoted"; return true;
            }
            if (action == LocalPartyAction::SwapSubGroup) {
                const auto other = std::find(p->members.begin(), p->members.end(), second);
                if (!second || second == target || other == p->members.end()) return reject("Choose a member of your raid");
                std::iter_swap(p->subgroups.begin() + long(index), p->subgroups.begin() + (other - p->members.begin()));
                result = "Raid groups swapped"; return true;
            }
            if (action == LocalPartyAction::ChangeSubGroup) {
                if (expectedInvite >= kLocalRaidSubgroups) return reject("Invalid raid group");
                const auto group = uint8_t(expectedInvite);
                if (p->subgroups[index] == group) { result = "Raid group unchanged"; return true; }
                if (std::count(p->subgroups.begin(), p->subgroups.end(), group) >= long(kLocalRaidSubgroupSize)) return reject("That raid group is full");
                p->subgroups[index] = group; result = "Raid group changed"; return true;
            }
            return reject("Invalid party action");
        }
        if (action != LocalPartyAction::Leave && current->members.front() != self)
            return reject("Only the party leader can do that");
        const uint64_t selected = action == LocalPartyAction::Leave ? self : target;
        if (!selected || (action != LocalPartyAction::Leave && selected == self) ||
            std::find(current->members.begin(), current->members.end(), selected) == current->members.end())
            return reject("Choose another member of your party");
        auto member = std::find(p->members.begin(), p->members.end(), selected);
        const size_t index = size_t(member - p->members.begin());
        if (action == LocalPartyAction::Promote) {
            // Group::ChangeLeader: the leader's subgroup does not move; a new leader is no assistant.
            std::iter_swap(p->members.begin(), member); std::iter_swap(p->subgroups.begin(), p->subgroups.begin() + index);
            std::erase(p->assistants, selected); result = "Party leader changed";
        } else {
            erase(*p, index); result = action == LocalPartyAction::Leave ? "Left the party" : "Player removed from the party";
        }
        prune(now, online); return true;
    }

    // CMSG_LOOT_METHOD from the leader (WorldSession::HandleLootMethodOpcode): the method and the threshold
    // (ITEM_QUALITY_UNCOMMON .. ARTIFACT).
    // MASTER_LOOT: `master` the master looter (HandleLootMethodOpcode: `if (lootMethod == MASTER_LOOT &&
    // !group->IsMember(lootMaster)) return;`); 0 names the leader, as the client's own menu does.
    bool setLootRules(uint64_t self, uint8_t method, uint8_t threshold, uint64_t master, std::string& result) {
        auto p = std::find_if(parties_.begin(), parties_.end(), [&](const auto& v) {
            return std::find(v.members.begin(), v.members.end(), self) != v.members.end(); });
        if (p == parties_.end()) { result = "You are not in a party"; return false; }
        if (p->members.front() != self) { result = "Only the party leader can do that"; return false; }
        if (method > 4 || threshold < 2 || threshold > 6) { result = "Invalid loot method"; return false; }
        if (method == 2) {
            if (!master) master = self;
            if (std::find(p->members.begin(), p->members.end(), master) == p->members.end()) {
                result = "That player is not in your party"; return false; }
        } else master = 0;
        p->lootMethod = method; p->lootThreshold = threshold; p->masterLooter = master;
        static const char* names[] = {"Free for All", "Round Robin", "Master Loot", "Group Loot", "Need before Greed"};
        result = std::string("Looting changed to ") + names[method]; return true;
    }

    // LFGMgr::MakeNewGroup: the members leave their own parties (Group::RemoveMember) and a new
    // party is made, leader first; or the proposal's own party takes the newcomers (Group::AddMember).
    // Returns the party id, 0 when it could not be made.
    uint32_t formFinderGroup(const std::vector<uint64_t>& members, uint32_t existing) {
        if (members.size() < 2 || members.size() > 5) return 0;
        auto next = parties_;
        auto own = existing ? std::find_if(next.begin(), next.end(), [&](const auto& v) { return v.id == existing; }) : next.end();
        if (existing && own == next.end()) return 0;
        for (const auto guid : members) {
            for (auto& p : next) {
                if (own != next.end() && p.id == own->id) continue;
                const auto at = std::find(p.members.begin(), p.members.end(), guid);
                if (at != p.members.end()) erase(p, size_t(at - p.members.begin()));
            }
        }
        uint32_t id = existing;
        if (own != next.end()) {
            for (const auto guid : members)
                if (std::find(own->members.begin(), own->members.end(), guid) == own->members.end()) {
                    if (own->members.size() >= own->capacity()) continue;   // Group::IsFull
                    own->members.push_back(guid); own->subgroups.push_back(0);
                }
        } else {
            if (next.size() >= MaxParties || nextParty_ == UINT32_MAX) return 0;
            LocalParty created; created.id = nextParty_ + 1; created.members = members; created.subgroups.assign(members.size(), 0);
            next.push_back(std::move(created));
            id = nextParty_ + 1;
        }
        next.erase(std::remove_if(next.begin(), next.end(), [&](const auto& p) { return p.members.size() < 2 && p.id != id; }), next.end());
        parties_ = std::move(next);
        if (id != existing) ++nextParty_;
        for (auto it = invites_.begin(); it != invites_.end();)
            it = std::find(members.begin(), members.end(), it->to) != members.end() ? invites_.erase(it) : it + 1;
        return id;
    }
    // Player::RemoveFromGroup with GROUP_REMOVEMETHOD_KICK_LFG (a passed kick vote).
    bool removeMember(uint64_t guid) {
        for (auto& p : parties_) {
            const auto at = std::find(p.members.begin(), p.members.end(), guid);
            if (at == p.members.end()) continue;
            p.subgroups.resize(p.members.size(), 0);
            erase(p, size_t(at - p.members.begin()));
            parties_.erase(std::remove_if(parties_.begin(), parties_.end(), [](const auto& v) { return v.members.size() < 2; }), parties_.end());
            return true;
        }
        return false;
    }
    const LocalParty* partyById(uint32_t id) const {
        for (const auto& p : parties_) if (p.id == id) return &p;
        return nullptr;
    }

private:
    static const LocalPartyActor* actor(const std::vector<LocalPartyActor>& actors, uint64_t guid) {
        for (const auto& a : actors) if (a.guid == guid) return &a;
        return nullptr;
    }
    static uint8_t team(uint8_t race) {
        switch (race) {
            case 1: case 3: case 4: case 7: case 11: return 1;
            case 2: case 5: case 6: case 8: case 10: return 2;
            default: return 0;
        }
    }
    // Group::IsLeader / IsAssistant: who may invite (a raid assistant too).
    static bool mayInvite(const LocalParty& p, uint64_t guid) { return !p.members.empty() && (p.members.front() == guid || (p.raid && p.assistant(guid))); }
    static uint8_t freeSubgroup(const LocalParty& p) {
        if (!p.raid) return 0;
        for (uint8_t g = 0; g < kLocalRaidSubgroups; ++g)
            if (size_t(std::count(p.subgroups.begin(), p.subgroups.end(), g)) < kLocalRaidSubgroupSize) return g;
        return uint8_t(kLocalRaidSubgroups);
    }
    static void erase(LocalParty& p, size_t index) {
        std::erase(p.assistants, p.members[index]);
        if (p.mainTank == p.members[index]) p.mainTank = 0; // 4.987
        if (p.mainAssist == p.members[index]) p.mainAssist = 0;
        p.members.erase(p.members.begin() + long(index));
        if (index < p.subgroups.size()) p.subgroups.erase(p.subgroups.begin() + long(index));
    }
    void eraseInvite(uint32_t id) {
        invites_.erase(std::remove_if(invites_.begin(), invites_.end(),
            [&](const auto& i) { return i.id == id; }), invites_.end());
    }
    std::vector<LocalParty> parties_;
    std::vector<LocalPartyInvite> invites_;
    uint32_t nextParty_ = 0, nextInvite_ = 0;
};

// Public UI/transport data deliberately excludes bags, bank, recipes and quest
// history. Party health updates must not copy entire saved characters.
struct LocalPartyMember {
    uint64_t guid = 0;
    std::string name;
    uint32_t mapId = 0, instanceId = 0, health = 0, maxHealth = 0, power = 0, maxPower = 0;
    float x = 0, y = 0, z = 0;
    uint8_t race = 0, classId = 0, level = 0, powerType = 0;
    bool dead = false;
    uint8_t subgroup = 0, flags = 0; // 4.866 the raid subgroup (0-7) and MEMBER_FLAG_ASSISTANT (0x01)
    bool operator==(const LocalPartyMember&) const = default;
};
// one loot roll as a member of it sees it (SMSG_LOOT_START_ROLL, SMSG_LOOT_ROLL_WON / ALL_PASSED).
struct LocalLootRollView {
    uint32_t id = 0; uint64_t npc = 0; uint32_t itemId = 0; uint16_t count = 0; uint32_t remainingMs = 0;
    bool needBeforeGreed = false, done = false, disenchant = false; uint8_t myVote = 255; uint64_t winner = 0; uint8_t winType = 0, winRoll = 0; // 4.981 disenchant
    bool operator==(const LocalLootRollView&) const = default;
};
inline constexpr size_t kLocalLootRollViewMax = 24;
// Group::MasterLoot as the master looter sees it: the over-threshold items of the corpse they opened last
// (LOOT_SLOT_TYPE_MASTER) and SMSG_LOOT_MASTER_LIST's candidates; `openSerial` grows each time a corpse is opened.
struct LocalMasterLootSlot { uint32_t id = 0, itemId = 0; uint16_t count = 0; bool operator==(const LocalMasterLootSlot&) const = default; };
inline constexpr size_t kLocalMasterLootViewMax = 16;
struct LocalMasterLootView {
    uint64_t npc = 0; uint32_t openSerial = 0;
    std::vector<LocalMasterLootSlot> items; std::vector<uint64_t> candidates;
    bool operator==(const LocalMasterLootView&) const = default;
};
// P20 LAN269 the loot window a character has open on a corpse (Player::SendLoot's SMSG_LOOT_RESPONSE with its LootView):
// the corpse - P20 LAN270 or any other loot source (`npc` the loot's guid: a creature, a GameObject or an item; `type` the
// LootType SMSG_LOOT_RESPONSE names: 1 LOOT_CORPSE, 2 PICKPOCKETING, 3 FISHING, 4 DISENCHANTING, 6 SKINNING, 7
// PROSPECTING, 8 MILLING) -, `openSerial` (grows with each CMSG_LOOT that opens it), the coin left (Loot::gold) and the items still in it
// with their loot slots (the index into Loot::items; a taken item leaves its slot empty - SMSG_LOOT_REMOVED). A taken
// coin is SMSG_LOOT_CLEAR_MONEY, a closed window (npc 0) SMSG_LOOT_RELEASE_RESPONSE.
struct LocalLootWindowSlot { uint8_t slot = 0; uint32_t itemId = 0, count = 0; bool operator==(const LocalLootWindowSlot&) const = default; };
inline constexpr size_t kLocalLootWindowMax = 50; // MAX_NR_LOOT_ITEMS 18 + MAX_NR_QUEST_ITEMS 32 (kLocalMaxNpcLootStacks)
struct LocalLootWindowView {
    uint64_t npc = 0; uint32_t openSerial = 0, money = 0; uint8_t type = 0;
    std::vector<LocalLootWindowSlot> slots;
    bool operator==(const LocalLootWindowView&) const = default;
};
struct LocalPartyView {
    uint32_t partyId = 0, inviteId = 0;
    uint64_t inviter = 0;
    std::string inviterName;
    std::vector<LocalPartyMember> members; // Includes self; leader first.
    std::array<uint64_t,8> icons{}; // 4.855 the group's raid target icons (Star .. Skull), each on at most one unit
    uint8_t lootMethod = 0, lootThreshold = 2; // 4.862
    uint64_t lootMaster = 0; // 4.1492 SMSG_GROUP_LIST's master looter (MASTER_LOOT only)
    bool raid = false; // 4.866 GROUP_TYPE_RAID
    bool operator==(const LocalPartyView&) const = default;
};

} // namespace wowee::game
