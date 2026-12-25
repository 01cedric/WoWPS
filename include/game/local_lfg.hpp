#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <set>
#include <vector>

namespace wowee::game {

// Host-owned Dungeon Finder state (4.913), pinned to AzerothCore 4e80596
// LFG.h, LFGMgr.cpp and LFGQueue.cpp. Like LocalArathiBasin it holds the
// deterministic rules alone: role checks, the queue with its compatibles,
// proposals and kick votes. The host feeds joins, answers and the clock and
// runs groups, teleports, auras and rewards from the events it drains.
inline constexpr uint8_t kLocalLfgRoleNone = 0x00, kLocalLfgRoleLeader = 0x01, kLocalLfgRoleTank = 0x02,
                         kLocalLfgRoleHealer = 0x04, kLocalLfgRoleDamage = 0x08;
inline constexpr uint8_t kLocalLfgTanksNeeded = 1, kLocalLfgHealersNeeded = 1, kLocalLfgDpsNeeded = 3;
inline constexpr size_t kLocalLfgGroupSize = 5;                 // MAXGROUPSIZE
inline constexpr uint64_t kLocalLfgRoleCheckMs = 45000;          // LFG_TIME_ROLECHECK
inline constexpr uint64_t kLocalLfgProposalMs = 40000;           // LFG_TIME_PROPOSAL
inline constexpr uint64_t kLocalLfgBootMs = 120000;              // LFG_TIME_BOOT
inline constexpr uint64_t kLocalLfgQueueUpdateMs = 8000;         // LFG_QUEUEUPDATE_INTERVAL
inline constexpr uint64_t kLocalLfgQueueExpireMs = 2ull * 3600 * 1000; // UpdateQueueTimers: 2 * HOUR
inline constexpr uint32_t kLocalLfgKickVotesNeeded = 3;          // LFG_GROUP_KICK_VOTES_NEEDED
inline constexpr uint32_t kLocalLfgSpellDungeonCooldown = 71328, kLocalLfgSpellDungeonDeserter = 71041,
                          kLocalLfgSpellLuckOfTheDraw = 72221;
inline constexpr uint32_t kLocalLfgDeclineCooldownMs = 150000;   // RemoveProposal: 71328 for 150 s
inline constexpr uint32_t kLocalLfgRandomNormalTbc = 259, kLocalLfgRandomHeroicTbc = 260,
                          kLocalLfgRandomNormalWotlk = 261, kLocalLfgRandomHeroicWotlk = 262;

using LocalLfgRoles = std::map<uint64_t, uint8_t>;   // LfgRolesMap, ordered by guid like std::map<ObjectGuid>
using LocalLfgDungeons = std::set<uint32_t>;         // LfgDungeonSet

// LFGMgr::CheckGroupRoles: assigns one role to every member (recursing over
// the multi-role ones in damage, healer, tank order) and returns
// 8 * tanks + 4 * healers + damage, or 0 when 1/1/3 cannot be met.
inline uint8_t localLfgCheckGroupRoles(LocalLfgRoles& groles) {
    if (groles.empty()) return 0;
    uint8_t damage = 0, tank = 0, healer = 0;
    for (auto it = groles.begin(); it != groles.end(); ++it) {
        const uint8_t role = it->second & ~kLocalLfgRoleLeader;
        if (role == kLocalLfgRoleNone) return 0;
        if (role & kLocalLfgRoleDamage) {
            if (role != kLocalLfgRoleDamage) {
                it->second -= kLocalLfgRoleDamage;
                if (const uint8_t x = localLfgCheckGroupRoles(groles)) return x;
                it->second += kLocalLfgRoleDamage;
            } else if (damage == kLocalLfgDpsNeeded) return 0;
            else ++damage;
        }
        if (role & kLocalLfgRoleHealer) {
            if (role != kLocalLfgRoleHealer) {
                it->second -= kLocalLfgRoleHealer;
                if (const uint8_t x = localLfgCheckGroupRoles(groles)) return x;
                it->second += kLocalLfgRoleHealer;
            } else if (healer == kLocalLfgHealersNeeded) return 0;
            else ++healer;
        }
        if (role & kLocalLfgRoleTank) {
            if (role != kLocalLfgRoleTank) {
                it->second -= kLocalLfgRoleTank;
                if (const uint8_t x = localLfgCheckGroupRoles(groles)) return x;
                it->second += kLocalLfgRoleTank;
            } else if (tank == kLocalLfgTanksNeeded) return 0;
            else ++tank;
        }
    }
    if (size_t(tank + healer + damage) == groles.size()) return uint8_t(8 * tank + 4 * healer + damage);
    return 0;
}

// Lfg5Guids: up to five queue guids (players or groups); insert keeps them
// ascending, forceInsertFront puts the new one first for the check order.
struct LocalLfgGuids {
    std::array<uint64_t, 5> guids{};
    LocalLfgRoles roles;
    bool empty() const { return !guids[0]; }
    size_t size() const { size_t n = 0; while (n < 5 && guids[n]) ++n; return n; }
    bool hasGuid(uint64_t g) const { return g && std::find(guids.begin(), guids.end(), g) != guids.end(); }
    void clear() { guids = {}; roles.clear(); }
    void insert(uint64_t g) {
        size_t n = size();
        if (n == 5) return;
        size_t i = n;
        while (i && guids[i - 1] > g) { guids[i] = guids[i - 1]; --i; }
        guids[i] = g;
    }
    void forceInsertFront(uint64_t g) {
        for (size_t i = 4; i; --i) guids[i] = guids[i - 1];
        guids[0] = g;
    }
    void remove(uint64_t g) {
        auto it = std::find(guids.begin(), guids.end(), g);
        if (it == guids.end() || !g) return;
        std::copy(it + 1, guids.end(), it);
        guids[4] = 0;
    }
    bool operator<(const LocalLfgGuids& o) const { return guids < o.guids; }
};

enum class LocalLfgState : uint8_t { None = 0, RoleCheck = 1, Queued = 2, Proposal = 3, Boot = 4,
                                     Dungeon = 5, FinishedDungeon = 6 };
enum class LocalLfgCompatibility : uint8_t { Pending, WrongStatus, TooMuchPlayers, MultipleLfgGroups,
                                             HasIgnores, NoRoles, NoDungeons, WithLessPlayers, BadStates, Match };
enum class LocalLfgRoleCheckState : uint8_t { Default = 0, Finished = 1, Initialiting = 2, MissingRole = 3,
                                              WrongRoles = 4, Aborted = 5, NoRole = 6 };
enum class LocalLfgAnswer : int8_t { Pending = -1, Deny = 0, Agree = 1 };
enum class LocalLfgProposalState : uint8_t { Initiating = 0, Failed = 1, Success = 2 };

struct LocalLfgProposalPlayer {
    uint8_t role = 0;
    uint64_t group = 0;
    LocalLfgAnswer accept = LocalLfgAnswer::Pending;
};
struct LocalLfgProposal {
    uint32_t id = 0, dungeon = 0, encounters = 0;
    uint64_t leader = 0, group = 0, cancelMs = 0;
    bool isNew = true;
    LocalLfgProposalState state = LocalLfgProposalState::Initiating;
    std::map<uint64_t, LocalLfgProposalPlayer> players;
    LocalLfgGuids queues;
};
struct LocalLfgRoleCheck {
    uint64_t leader = 0, cancelMs = 0;
    uint32_t randomDungeon = 0;
    LocalLfgRoleCheckState state = LocalLfgRoleCheckState::Initialiting;
    LocalLfgRoles roles;
    LocalLfgDungeons dungeons;
};
struct LocalLfgBoot {
    bool inProgress = false;
    uint64_t victim = 0, cancelMs = 0;
    std::map<uint64_t, LocalLfgAnswer> votes;
};
struct LocalLfgWaitTime { int32_t time = -1; uint32_t number = 0; };

enum class LocalLfgEventKind : uint8_t {
    RoleCheckFinished,  // group queued
    RoleCheckFailed,    // reason = LocalLfgRoleCheckState
    ProposalCreated,    // proposal id
    ProposalSucceeded,  // the host makes the group (MakeNewGroup) from proposal()
    ProposalFailed,     // guid removed; declined = it said no (gets 71328 for 150 s)
    ProposalRequeued,   // guid back in the queue at the front
    BootPassed,         // guid = victim, group
    BootFailed,
    QueueExpired,       // two hours without a group
};
struct LocalLfgEvent {
    LocalLfgEventKind kind{};
    uint32_t proposal = 0;
    uint64_t guid = 0, group = 0;
    uint8_t reason = 0;
    bool declined = false;
};

class LocalLfg {
public:
    struct QueueData {
        uint64_t joinMs = 0;
        LocalLfgDungeons dungeons;
        LocalLfgRoles roles;
        bool lfgGroup = false;
    };

    // HasIgnore(a, b); by default nobody ignores anybody.
    void setIgnoreCheck(std::function<bool(uint64_t, uint64_t)> f) { ignores_ = std::move(f); }
    // urand(0, n - 1) for the leader coin and the random dungeon pick.
    void setRandom(std::function<uint32_t(uint32_t)> f) { random_ = std::move(f); }

    LocalLfgState state(uint64_t guid) const {
        auto it = states_.find(guid);
        return it == states_.end() ? LocalLfgState::None : it->second;
    }
    void setState(uint64_t guid, LocalLfgState s) { if (guid) states_[guid] = s; }
    const LocalLfgDungeons& selectedDungeons(uint64_t guid) const {
        static const LocalLfgDungeons none;
        auto it = selected_.find(guid);
        return it == selected_.end() ? none : it->second;
    }
    uint8_t roles(uint64_t guid) const { auto it = roles_.find(guid); return it == roles_.end() ? 0 : it->second; }
    bool queued(uint64_t guid) const { return queue_.count(guid) != 0; }
    const QueueData* queueEntry(uint64_t guid) const { auto it = queue_.find(guid); return it == queue_.end() ? nullptr : &it->second; }
    const std::map<uint64_t, QueueData>& queueEntries() const { return queue_; }
    const std::map<uint64_t, LocalLfgRoleCheck>& roleChecks() const { return roleChecks_; }
    const std::map<uint64_t, LocalLfgBoot>& boots() const { return boots_; }
    const std::map<uint32_t, LocalLfgProposal>& proposals() const { return proposals_; }
    const LocalLfgProposal* proposal(uint32_t id) const { auto it = proposals_.find(id); return it == proposals_.end() ? nullptr : &it->second; }
    const LocalLfgRoleCheck* roleCheck(uint64_t group) const { auto it = roleChecks_.find(group); return it == roleChecks_.end() ? nullptr : &it->second; }
    const LocalLfgBoot* boot(uint64_t group) const { auto it = boots_.find(group); return it == boots_.end() ? nullptr : &it->second; }
    size_t compatibleCount() const { return compatibles_.size(); }
    LocalLfgWaitTime waitTime(uint8_t role, uint32_t dungeon) const {
        const auto& store = role == kLocalLfgRoleTank ? waitTank_ : role == kLocalLfgRoleHealer ? waitHealer_ :
            role == kLocalLfgRoleDamage ? waitDps_ : waitAvg_;
        auto it = store.find(dungeon);
        return it == store.end() ? LocalLfgWaitTime{} : it->second;
    }
    std::vector<LocalLfgEvent> drainEvents() { std::vector<LocalLfgEvent> out; out.swap(events_); return out; }

    // A solo join (LFGMgr::JoinLfg without a group): queued at once. The queue
    // holds the expanded dungeons; `selected` is what SetSelectedDungeons keeps
    // (the random dungeon itself, or nothing new when continuing a dungeon).
    bool joinPlayer(uint64_t player, uint8_t roles, const LocalLfgDungeons& dungeons, uint64_t nowMs,
                    const LocalLfgDungeons* selected = nullptr) {
        if (!player || dungeons.empty() || (roles & ~kLocalLfgRoleLeader) < kLocalLfgRoleTank) return false;
        const auto s = state(player);
        if (s != LocalLfgState::None && s != LocalLfgState::FinishedDungeon && s != LocalLfgState::Dungeon) return false;
        selected_[player] = selected ? *selected : dungeons;
        roles_[player] = roles;
        setState(player, LocalLfgState::Queued);
        addQueueData(player, nowMs, dungeons, LocalLfgRoles{{player, roles}}, false);
        return true;
    }

    // A group join starts a role check; the leader's roles count at once
    // (UpdateRoleCheck(gguid, guid, roles) right after the check is made).
    bool joinGroup(uint64_t group, uint64_t leader, const std::vector<uint64_t>& members, uint8_t leaderRoles,
                   const LocalLfgDungeons& dungeons, bool lfgGroup, uint64_t nowMs, uint32_t randomDungeon = 0,
                   const LocalLfgDungeons* selected = nullptr) {
        if (!group || !leader || members.empty() || members.size() > kLocalLfgGroupSize || dungeons.empty() ||
            std::find(members.begin(), members.end(), leader) == members.end()) return false;
        const auto gs = state(group);
        if (gs != LocalLfgState::None && gs != LocalLfgState::FinishedDungeon && !(lfgGroup && gs == LocalLfgState::Dungeon)) return false;
        LocalLfgRoleCheck check;
        check.leader = leader;
        check.cancelMs = nowMs + kLocalLfgRoleCheckMs;
        check.randomDungeon = randomDungeon;
        check.dungeons = dungeons;
        for (const auto m : members) check.roles[m] = kLocalLfgRoleNone;
        roleChecks_[group] = std::move(check);
        groupLfg_[group] = lfgGroup;
        groupJoinMs_[group] = nowMs;
        setState(group, LocalLfgState::RoleCheck);
        for (const auto m : members) { setState(m, LocalLfgState::RoleCheck); if (selected) selected_[m] = *selected; else if (!selected_.count(m)) selected_[m] = dungeons; }
        if (selected) selected_[group] = *selected; else if (!selected_.count(group)) selected_[group] = dungeons;
        updateRoleCheck(group, leader, leaderRoles);
        return true;
    }

    // LFGMgr::UpdateRoleCheck; guid 0 aborts the check.
    void updateRoleCheck(uint64_t group, uint64_t guid = 0, uint8_t roles = kLocalLfgRoleNone) {
        auto it = roleChecks_.find(group);
        if (!group || it == roleChecks_.end()) return;
        auto& check = it->second;
        if (!guid) check.state = LocalLfgRoleCheckState::Aborted;
        else if (roles < kLocalLfgRoleTank) check.state = LocalLfgRoleCheckState::NoRole;
        else {
            if (!check.roles.count(guid)) return;
            check.roles[guid] = roles;
            if (std::all_of(check.roles.begin(), check.roles.end(), [](const auto& r) { return r.second != kLocalLfgRoleNone; })) {
                LocalLfgRoles assigned = check.roles;
                check.state = localLfgCheckGroupRoles(assigned) ? LocalLfgRoleCheckState::Finished
                                                                : LocalLfgRoleCheckState::WrongRoles;
            }
        }
        if (check.state == LocalLfgRoleCheckState::Initialiting) return;
        if (check.state == LocalLfgRoleCheckState::Finished) {
            for (const auto& [p, r] : check.roles) { setState(p, LocalLfgState::Queued); roles_[p] = r; }
            setState(group, LocalLfgState::Queued);
            events_.push_back({LocalLfgEventKind::RoleCheckFinished, 0, check.leader, group, uint8_t(check.state)});
            addQueueData(group, groupJoinMs_[group], check.dungeons, check.roles, groupLfg_[group]);
        } else {
            for (const auto& r : check.roles) restoreState(r.first);
            restoreState(group);
            events_.push_back({LocalLfgEventKind::RoleCheckFailed, 0, check.leader, group, uint8_t(check.state)});
        }
        roleChecks_.erase(it);
    }

    // LFGMgr::LeaveLfg for a player (group = 0) or a whole group.
    void leave(uint64_t guid, uint64_t group = 0) {
        const uint64_t self = group ? group : guid;
        switch (state(self)) {
        case LocalLfgState::Queued:
            if (group) for (const auto m : membersOf(group)) setState(m, LocalLfgState::None);
            removeFromQueue(self);
            setState(self, LocalLfgState::None);
            break;
        case LocalLfgState::RoleCheck:
            if (group) updateRoleCheck(group);
            break;
        case LocalLfgState::Proposal: {
            const uint64_t pguid = group && guid == group ? leaderOf(group) : guid;
            for (auto it = proposals_.begin(); it != proposals_.end(); ++it) {
                auto p = it->second.players.find(pguid);
                if (p == it->second.players.end()) continue;
                p->second.accept = LocalLfgAnswer::Deny;
                removeProposal(it, false);
                break;
            }
            break;
        }
        case LocalLfgState::Dungeon: case LocalLfgState::FinishedDungeon: case LocalLfgState::Boot:
            if (guid != group) setState(guid, LocalLfgState::None);
            break;
        case LocalLfgState::None:
            break;
        }
    }

    // LFGMgr::UpdateProposal.
    void answerProposal(uint32_t id, uint64_t guid, bool accept, uint64_t nowMs) {
        auto it = proposals_.find(id);
        if (it == proposals_.end()) return;
        auto& proposal = it->second;
        auto p = proposal.players.find(guid);
        if (p == proposal.players.end()) return;
        p->second.accept = accept ? LocalLfgAnswer::Agree : LocalLfgAnswer::Deny;
        if (!accept) { removeProposal(it, false); return; }
        for (const auto& [g, pl] : proposal.players) if (pl.accept != LocalLfgAnswer::Agree) return;

        proposal.state = LocalLfgProposalState::Success;
        for (const auto& [pguid, pl] : proposal.players) {
            const auto& sel = selectedDungeons(pguid);
            const uint32_t dungeonId = sel.empty() ? proposal.dungeon : *sel.begin();
            const uint64_t joined = joinTime(pl.group ? pl.group : pguid);
            const int32_t waitTime = int32_t((nowMs - std::min(nowMs, joined)) / 1000);
            const uint8_t role = roles(pguid) & ~kLocalLfgRoleLeader;
            auto& store = role == kLocalLfgRoleDamage ? waitDps_ : role == kLocalLfgRoleHealer ? waitHealer_ :
                role == kLocalLfgRoleTank ? waitTank_ : waitAvg_;
            auto& wt = store[dungeonId];
            const uint32_t old = wt.number++;
            wt.time = int32_t((int64_t(wt.time) * old + waitTime) / int64_t(wt.number));
            setState(pguid, LocalLfgState::Dungeon);
        }
        for (size_t i = 0; i < 5 && proposal.queues.guids[i]; ++i) {
            const uint64_t q = proposal.queues.guids[i];
            queue_.erase(q);
            if (isGroup(q)) setState(q, LocalLfgState::Dungeon);
        }
        events_.push_back({LocalLfgEventKind::ProposalSucceeded, id, proposal.leader, proposal.group});
        succeeded_[id] = proposal;
        proposals_.erase(it);
    }
    // The proposal as it stood when it succeeded, for MakeNewGroup.
    const LocalLfgProposal* succeededProposal(uint32_t id) const {
        auto it = succeeded_.find(id); return it == succeeded_.end() ? nullptr : &it->second;
    }
    void forgetSucceeded(uint32_t id) { succeeded_.erase(id); }

    // LFGMgr::InitBoot / UpdateBoot. The host only allows it inside a
    // dungeon-finder group with kicks left (it owns DecreaseKicksLeft).
    bool initBoot(uint64_t group, uint64_t kicker, uint64_t victim, const std::vector<uint64_t>& players, uint64_t nowMs) {
        if (!group || !kicker || !victim || kicker == victim || boots_.count(group)) return false;
        setState(group, LocalLfgState::Boot);
        auto& boot = boots_[group];
        boot.inProgress = true;
        boot.cancelMs = nowMs + kLocalLfgBootMs;
        boot.victim = victim;
        for (const auto p : players) { setState(p, LocalLfgState::Boot); boot.votes[p] = LocalLfgAnswer::Pending; }
        boot.votes[victim] = LocalLfgAnswer::Deny;
        boot.votes[kicker] = LocalLfgAnswer::Agree;
        return true;
    }
    void voteBoot(uint64_t group, uint64_t guid, bool accept) {
        auto it = boots_.find(group);
        if (it == boots_.end()) return;
        auto& boot = it->second;
        auto vote = boot.votes.find(guid);
        if (vote == boot.votes.end() || vote->second != LocalLfgAnswer::Pending) return; // can't vote twice
        vote->second = accept ? LocalLfgAnswer::Agree : LocalLfgAnswer::Deny;
        uint32_t votes = 0, agree = 0;
        for (const auto& v : boot.votes) {
            if (v.second == LocalLfgAnswer::Pending) continue;
            ++votes;
            if (v.second == LocalLfgAnswer::Agree) ++agree;
        }
        if (agree < kLocalLfgKickVotesNeeded && votes - agree < kLocalLfgKickVotesNeeded) return;
        boot.inProgress = false;
        for (const auto& v : boot.votes) if (v.first != boot.victim) setState(v.first, LocalLfgState::Dungeon);
        setState(group, LocalLfgState::Dungeon);
        // Only exactly three yes votes kick, as the reference compares with ==.
        events_.push_back({agree == kLocalLfgKickVotesNeeded ? LocalLfgEventKind::BootPassed : LocalLfgEventKind::BootFailed,
                           0, boot.victim, group});
        boots_.erase(it);
    }

    // LFGMgr::Update: task 0 (obsolete role checks, proposals, kicks), then
    // task 1 (one new queue entry looks for groups, else the queue timers).
    void update(uint64_t nowMs) {
        for (auto it = roleChecks_.begin(); it != roleChecks_.end();) {
            auto cur = it++;
            if (nowMs < cur->second.cancelMs) continue;
            cur->second.state = LocalLfgRoleCheckState::MissingRole;
            for (const auto& r : cur->second.roles) restoreState(r.first);
            restoreState(cur->first);
            events_.push_back({LocalLfgEventKind::RoleCheckFailed, 0, cur->second.leader, cur->first,
                               uint8_t(LocalLfgRoleCheckState::MissingRole)});
            roleChecks_.erase(cur);
        }
        for (auto it = proposals_.begin(); it != proposals_.end();) {
            auto cur = it++;
            if (cur->second.cancelMs < nowMs) removeProposal(cur, true);
        }
        for (auto it = boots_.begin(); it != boots_.end();) {
            auto cur = it++;
            if (cur->second.cancelMs >= nowMs) continue;
            for (const auto& v : cur->second.votes) setState(v.first, LocalLfgState::Dungeon);
            setState(cur->first, LocalLfgState::Dungeon);
            events_.push_back({LocalLfgEventKind::BootFailed, 0, cur->second.victim, cur->first});
            boots_.erase(cur);
        }
        if (!findGroups(nowMs)) updateQueueTimers(nowMs);
    }

    bool isGroup(uint64_t g) const { return groupLfg_.count(g) != 0; }   // ObjectGuid::IsGroup: joined through joinGroup
    // Members recorded for a queued group (its roles map).
    std::vector<uint64_t> membersOf(uint64_t group) const {
        std::vector<uint64_t> out;
        auto it = queue_.find(group);
        if (it != queue_.end()) for (const auto& r : it->second.roles) out.push_back(r.first);
        return out;
    }

private:
    uint32_t urand(uint32_t n) {
        if (n <= 1) return 0;
        if (random_) return random_(n) % n;
        seed_ = seed_ * 6364136223846793005ull + 1442695040888963407ull;
        return uint32_t(seed_ >> 33) % n;
    }
    bool ignoring(uint64_t a, uint64_t b) const { return ignores_ && ignores_(a, b); }
    void restoreState(uint64_t guid) { setState(guid, LocalLfgState::None); }
    uint64_t leaderOf(uint64_t group) const {
        auto it = queue_.find(group);
        if (it != queue_.end())
            for (const auto& r : it->second.roles) if (r.second & kLocalLfgRoleLeader) return r.first;
        return 0;
    }
    uint64_t joinTime(uint64_t guid) const { auto it = queue_.find(guid); return it == queue_.end() ? 0 : it->second.joinMs; }

    void addQueueData(uint64_t guid, uint64_t joinMs, const LocalLfgDungeons& dungeons, const LocalLfgRoles& roles, bool lfgGroup) {
        auto& d = queue_[guid];
        d.joinMs = joinMs; d.dungeons = dungeons; d.roles = roles; d.lfgGroup = lfgGroup;
        lastRefresh_[guid] = joinMs;
        addToNewQueue(guid, false);
    }
    void addToNewQueue(uint64_t guid, bool front) {
        if (front) { restoredAfterProposal_.push_back(guid); newToQueue_.push_front(guid); }
        else newToQueue_.push_back(guid);
    }
    void removeFromNewQueue(uint64_t guid) { newToQueue_.remove(guid); restoredAfterProposal_.remove(guid); }
    void removeFromCompatibles(uint64_t guid) {
        for (auto& c : compatibles_) if (c.hasGuid(guid)) c.clear();
        compatiblesTemp_.remove_if([&](const LocalLfgGuids& c) { return c.hasGuid(guid); });
    }
    // LFGQueue::RemoveFromQueue; partial keeps the queue data (a proposal is pending).
    void removeFromQueue(uint64_t guid, bool partial = false) {
        removeFromNewQueue(guid);
        removeFromCompatibles(guid);
        if (!partial) { queue_.erase(guid); lastRefresh_.erase(guid); }
    }

    // LFGQueue::FindGroups: one new entry per update.
    bool findGroups(uint64_t nowMs) {
        if (newToQueue_.empty()) return false;
        const uint64_t newGuid = newToQueue_.front();
        const bool front = std::find(restoredAfterProposal_.begin(), restoredAfterProposal_.end(), newGuid) != restoredAfterProposal_.end();
        removeFromNewQueue(newGuid);
        findNewGroups(newGuid, nowMs);
        compatibles_.splice(front ? compatibles_.begin() : compatibles_.end(), compatiblesTemp_);
        compatiblesTemp_.clear();
        return true;
    }

    LocalLfgCompatibility findNewGroups(uint64_t newGuid, uint64_t nowMs) {
        uint64_t foundMask = 0;
        uint32_t foundCount = 0;
        std::set<LocalLfgGuids> current;
        for (const auto& c : compatibles_)
            if (c.hasGuid(newGuid)) { LocalLfgGuids k; k.guids = c.guids; current.insert(k); }
        auto self = LocalLfgCompatibility::Pending;
        if (current.empty()) {
            self = checkCompatibility(LocalLfgGuids{}, newGuid, foundMask, foundCount, current, nowMs);
            if (self != LocalLfgCompatibility::WithLessPlayers) return self;
        }
        for (auto it = compatibles_.begin(); it != compatibles_.end();) {
            auto cur = it++;
            if (cur->empty()) { compatibles_.erase(cur); continue; }
            const LocalLfgGuids with = *cur;   // a match clears entries of this list
            if (checkCompatibility(with, newGuid, foundMask, foundCount, current, nowMs) == LocalLfgCompatibility::Match)
                return LocalLfgCompatibility::Match;
            if ((foundMask & 0x3FFF3FFF3FFF3FFFull) == 0x3FFF3FFF3FFF3FFFull) break;
        }
        return self;
    }

    LocalLfgCompatibility checkCompatibility(const LocalLfgGuids& checkWith, uint64_t newGuid, uint64_t& foundMask,
                                             uint32_t& foundCount, const std::set<LocalLfgGuids>& current, uint64_t nowMs) {
        LocalLfgGuids check; check.guids = checkWith.guids;
        LocalLfgGuids strGuids; strGuids.guids = checkWith.guids;
        check.forceInsertFront(newGuid);
        strGuids.insert(newGuid);
        if (!current.empty() && current.count(strGuids)) return LocalLfgCompatibility::TooMuchPlayers;

        LocalLfgProposal proposal;
        LocalLfgDungeons proposalDungeons;
        std::map<uint64_t, uint64_t> proposalGroups;
        LocalLfgRoles proposalRoles;
        size_t numPlayers = 0, numLfgGroups = 0;
        uint64_t addToFoundMask = 0;
        for (size_t i = 0; i < 5 && check.guids[i] && numLfgGroups < 2 && numPlayers <= kLocalLfgGroupSize; ++i) {
            const uint64_t guid = check.guids[i];
            auto q = queue_.find(guid);
            if (q == queue_.end()) { removeFromQueue(guid); return LocalLfgCompatibility::Pending; }
            for (const auto& r : q->second.roles) proposalGroups[r.first] = isGroup(guid) ? guid : 0;
            numPlayers += q->second.roles.size();
            if (q->second.lfgGroup) { if (!numLfgGroups) proposal.group = guid; ++numLfgGroups; }
        }
        if (numLfgGroups > 1) return LocalLfgCompatibility::MultipleLfgGroups;

        if (check.size() == 1 && numPlayers < kLocalLfgGroupSize) {
            LocalLfgRoles roles = queue_[check.guids[0]].roles;
            const uint8_t result = localLfgCheckGroupRoles(roles);
            strGuids.roles = roles;
            compatiblesTemp_.push_back(strGuids);
            if (result && result <= 15)
                foundMask |= (1ull << (result - 1)) | (1ull << (16 + result - 1)) | (1ull << (32 + result - 1)) | (1ull << (48 + result - 1));
            return LocalLfgCompatibility::WithLessPlayers;
        }
        if (numPlayers > kLocalLfgGroupSize) return LocalLfgCompatibility::TooMuchPlayers;

        if (check.size() > 1) {
            for (size_t i = 0; i < 5 && check.guids[i]; ++i) {
                for (const auto& r : queue_[check.guids[i]].roles) {
                    auto p = proposalRoles.begin();
                    for (; p != proposalRoles.end(); ++p)
                        if (r.first == p->first || ignoring(r.first, p->first)) break;
                    if (p == proposalRoles.end()) proposalRoles[r.first] = r.second;
                    else break;
                }
            }
            if (numPlayers != proposalRoles.size()) return LocalLfgCompatibility::HasIgnores;
            const uint8_t result = localLfgCheckGroupRoles(proposalRoles);
            if (!result || result > 0xF) return LocalLfgCompatibility::NoRoles;
            // Every role combination counts four times, then only after ten compatibles.
            const uint64_t b0 = 1ull << (result - 1), b1 = b0 << 16, b2 = b0 << 32, b3 = b0 << 48;
            if (foundMask & b0) {
                if (foundMask & b1) {
                    if (foundMask & b2) {
                        if (foundMask & b3) { if (foundCount >= 10) return LocalLfgCompatibility::NoRoles; }
                        else addToFoundMask |= b3;
                    } else addToFoundMask |= b2;
                } else addToFoundMask |= b1;
            } else addToFoundMask |= b0;

            proposalDungeons = queue_[check.guids[0]].dungeons;
            for (size_t i = 1; i < 5 && check.guids[i]; ++i) {
                LocalLfgDungeons temporal;
                const auto& d = queue_[check.guids[i]].dungeons;
                std::set_intersection(proposalDungeons.begin(), proposalDungeons.end(), d.begin(), d.end(),
                                      std::inserter(temporal, temporal.begin()));
                proposalDungeons.swap(temporal);
            }
            if (proposalDungeons.empty()) return LocalLfgCompatibility::NoDungeons;
        } else {
            const auto& q = queue_[check.guids[0]];
            proposalDungeons = q.dungeons;
            proposalRoles = q.roles;
            localLfgCheckGroupRoles(proposalRoles);
        }

        if (numPlayers != kLocalLfgGroupSize) {
            strGuids.roles = proposalRoles;
            compatiblesTemp_.push_back(strGuids);
            foundMask |= addToFoundMask;
            ++foundCount;
            return LocalLfgCompatibility::WithLessPlayers;
        }

        proposal.queues = strGuids;
        proposal.isNew = numLfgGroups != 1;
        for (size_t i = 0; i < 5 && check.guids[i]; ++i)
            if (state(check.guids[i]) != LocalLfgState::Queued) return LocalLfgCompatibility::Pending; // AllQueued

        proposal.cancelMs = nowMs + kLocalLfgProposalMs;
        proposal.state = LocalLfgProposalState::Initiating;
        proposal.leader = 0;
        // SelectRandomContainerElement (DungeonSelectionCooldown is 0 by default: nothing filtered).
        {
            auto d = proposalDungeons.begin();
            std::advance(d, urand(uint32_t(proposalDungeons.size())));
            proposal.dungeon = *d;
        }
        bool leader = false;
        for (const auto& [pguid, role] : proposalRoles) {
            if (role & kLocalLfgRoleLeader) {
                if (!leader || !proposal.leader || urand(2)) proposal.leader = pguid;
                leader = true;
            } else if (!leader && (!proposal.leader || urand(2))) proposal.leader = pguid;
            auto& data = proposal.players[pguid];
            data.role = role;
            data.group = proposalGroups[pguid];
            if (!proposal.isNew && data.group && data.group == proposal.group) data.accept = LocalLfgAnswer::Agree;
        }
        for (size_t i = 0; i < 5 && proposal.queues.guids[i]; ++i) removeFromQueue(proposal.queues.guids[i], true);

        proposal.id = ++lastProposalId_;
        for (const auto& p : proposal.players) setState(p.first, LocalLfgState::Proposal);
        for (size_t i = 0; i < 5 && proposal.queues.guids[i]; ++i) setState(proposal.queues.guids[i], LocalLfgState::Proposal);
        events_.push_back({LocalLfgEventKind::ProposalCreated, proposal.id, proposal.leader, proposal.group});
        proposals_[proposal.id] = std::move(proposal);
        return LocalLfgCompatibility::Match;
    }

    // LFGMgr::RemoveProposal (failed: the 40 s ran out; else declined).
    void removeProposal(std::map<uint32_t, LocalLfgProposal>::iterator it, bool failed) {
        auto& proposal = it->second;
        proposal.state = LocalLfgProposalState::Failed;
        if (failed)
            for (auto& p : proposal.players) if (p.second.accept == LocalLfgAnswer::Pending) p.second.accept = LocalLfgAnswer::Deny;
        std::set<uint64_t> toRemove;
        for (auto& [guid, p] : proposal.players) {
            if (p.accept == LocalLfgAnswer::Agree) continue;
            if (p.accept == LocalLfgAnswer::Deny || failed) { p.accept = LocalLfgAnswer::Deny; toRemove.insert(p.group ? p.group : guid); }
        }
        for (const auto& [guid, p] : proposal.players) {
            const uint64_t gguid = p.group ? p.group : guid;
            if (toRemove.count(gguid)) {
                restoreState(guid);
                if (gguid != guid) restoreState(gguid);
                LocalLfgEvent e{LocalLfgEventKind::ProposalFailed, proposal.id, guid, p.group};
                e.declined = p.accept == LocalLfgAnswer::Deny;
                events_.push_back(e);
            } else {
                setState(guid, LocalLfgState::Queued);
                if (gguid != guid) setState(gguid, LocalLfgState::Queued);
                events_.push_back({LocalLfgEventKind::ProposalRequeued, proposal.id, guid, p.group});
            }
        }
        for (const auto g : toRemove) { removeFromQueue(g); proposal.queues.remove(g); }
        for (size_t i = 0; i < 5 && proposal.queues.guids[i]; ++i) addToNewQueue(proposal.queues.guids[i], true);
        proposals_.erase(it);
    }

    // LFGQueue::UpdateQueueTimers without the 8 s status packets: the two-hour
    // limit, and an entry with few compatibles looks again after a minute.
    void updateQueueTimers(uint64_t nowMs) {
        compatibles_.remove_if([](const LocalLfgGuids& c) { return c.empty(); });
        for (auto it = queue_.begin(); it != queue_.end();) {
            const uint64_t guid = it->first;
            if (state(guid) == LocalLfgState::Queued && nowMs - std::min(nowMs, it->second.joinMs) > kLocalLfgQueueExpireMs) {
                const auto members = it->second.roles;
                ++it;
                removeFromQueue(guid);
                for (const auto& m : members) setState(m.first, LocalLfgState::None);
                setState(guid, LocalLfgState::None);
                events_.push_back({LocalLfgEventKind::QueueExpired, 0, guid, isGroup(guid) ? guid : 0});
                continue;
            }
            if (state(guid) == LocalLfgState::Queued) {
                size_t best = 0, count = 0;
                for (const auto& c : compatibles_) if (c.hasGuid(guid)) { ++count; best = std::max(best, c.roles.size()); }
                auto& refreshed = lastRefresh_[guid];
                if (count && nowMs - std::min(nowMs, refreshed) >= 60000 && count < (kLocalLfgGroupSize - best) * 25 &&
                    std::find(newToQueue_.begin(), newToQueue_.end(), guid) == newToQueue_.end()) {
                    refreshed = nowMs;
                    addToNewQueue(guid, false);
                }
            }
            ++it;
        }
    }

    std::function<bool(uint64_t, uint64_t)> ignores_;
    std::function<uint32_t(uint32_t)> random_;
    uint64_t seed_ = 0x4c4647ull;
    uint32_t lastProposalId_ = 0;
    std::map<uint64_t, LocalLfgState> states_;
    std::map<uint64_t, LocalLfgDungeons> selected_;
    std::map<uint64_t, uint8_t> roles_;
    std::map<uint64_t, bool> groupLfg_;
    std::map<uint64_t, uint64_t> groupJoinMs_, lastRefresh_;
    std::map<uint64_t, QueueData> queue_;
    std::list<uint64_t> newToQueue_, restoredAfterProposal_;
    std::list<LocalLfgGuids> compatibles_, compatiblesTemp_;
    std::map<uint32_t, LocalLfgProposal> proposals_, succeeded_;
    std::map<uint64_t, LocalLfgRoleCheck> roleChecks_;
    std::map<uint64_t, LocalLfgBoot> boots_;
    std::map<uint32_t, LocalLfgWaitTime> waitAvg_, waitTank_, waitHealer_, waitDps_;
    std::vector<LocalLfgEvent> events_;
};

} // namespace wowee::game
