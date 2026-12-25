#pragma once
#include "game/local_lfg.hpp"
#include "game/local_lfg_dungeons.hpp"
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace wowee::game {

// Host side of the Dungeon Finder (4.915): what LFGMgr does around its queue
// (JoinLfg's checks, MakeNewGroup, TeleportPlayer, FinishDungeon, the group
// hooks of LFGScripts) as host-neutral rules. The realm supplies who is who
// (parties, auras, maps) and carries out the actions it drains.
inline constexpr uint8_t kLocalLfgJoinOk = 0, kLocalLfgJoinFailed = 1, kLocalLfgJoinInternalError = 4,
    kLocalLfgJoinNotMeetReqs = 5, kLocalLfgJoinPartyNotMeetReqs = 6, kLocalLfgJoinMixedRaidDungeon = 7,
    kLocalLfgJoinDisconnected = 9, kLocalLfgJoinDungeonInvalid = 11, kLocalLfgJoinDeserter = 12,
    kLocalLfgJoinPartyDeserter = 13, kLocalLfgJoinRandomCooldown = 14, kLocalLfgJoinPartyRandomCooldown = 15,
    kLocalLfgJoinTooMuchMembers = 16, kLocalLfgJoinUsingBgSystem = 17;
inline constexpr uint8_t kLocalLfgTeleportOk = 0, kLocalLfgTeleportPlayerDead = 1, kLocalLfgTeleportFalling = 2,
    kLocalLfgTeleportInVehicle = 3, kLocalLfgTeleportFatigue = 4, kLocalLfgTeleportInvalidLocation = 6,
    kLocalLfgTeleportCombat = 8;
inline constexpr uint8_t kLocalLfgGroupMaxKicks = 3;   // LFG_GROUP_MAX_KICKS

// One member as JoinLfg looks at it.
struct LocalLfgMemberFacts {
    uint64_t guid = 0;
    bool online = true, deserter = false, randomCooldown = false, inBattleground = false;
};
struct LocalLfgJoinRequest {
    uint64_t player = 0;
    uint8_t roles = 0;
    LocalLfgDungeons dungeons;
    std::string comment;
    // The player's party (0 alone) with every member, the player among them.
    uint64_t group = 0;
    std::vector<LocalLfgMemberFacts> members;
    size_t groupMembers = 0;   // Group::GetMembersCount, offline members included
};

enum class LocalLfgActionKind : uint8_t {
    JoinResult,       // value = LfgJoinResult, guid = the player who asked
    FormGroup,        // MakeNewGroup: members leader first, then tanks, healers, damage
    Teleport,         // guid into `dungeon` (the realm reports a failure with teleportFailed)
    TeleportOut,      // guid back to its entry point (TeleportToEntryPoint)
    AddAura,          // guid gets `spell` (durationMs 0 = the spell's own)
    RemoveAura,
    RewardQuest,      // guid is rewarded `quest` (RewardQuest without the quest log)
    Kick,             // group loses guid (GROUP_REMOVEMETHOD_KICK_LFG)
    OfferContinue,    // guid (the leader) may look for a replacement in `dungeon`
};
struct LocalLfgAction {
    LocalLfgActionKind kind{};
    uint64_t guid = 0, group = 0;
    uint32_t dungeon = 0, spell = 0, quest = 0, durationMs = 0, proposal = 0;
    uint8_t value = 0;
    std::vector<uint64_t> members{};
    uint8_t reason = 0;               // JoinResult: the role check state
};

class LocalLfgDirector {
public:
    struct GroupData {
        uint32_t dungeon = 0;            // the dungeon's Entry() (id + type << 24)
        uint8_t kicksLeft = kLocalLfgGroupMaxKicks;
        uint64_t leader = 0;
        std::set<uint64_t> players;
        bool luckOfTheDraw = false;      // Group::IsLfgWithBuff
        bool finished = false;
    };

    LocalLfg& queue() { return lfg_; }
    const LocalLfg& queue() const { return lfg_; }
    const GroupData* group(uint64_t g) const { auto it = groups_.find(g); return it == groups_.end() ? nullptr : &it->second; }
    uint64_t groupOf(uint64_t player) const { auto it = playerGroup_.find(player); return it == playerGroup_.end() ? 0 : it->second; }
    bool isLfgGroup(uint64_t g) const { return groups_.count(g) != 0; }
    const std::string& comment(uint64_t guid) const { static const std::string none; auto it = comments_.find(guid); return it == comments_.end() ? none : it->second; }
    uint8_t randomPlayersCount(uint64_t guid) const { auto it = randomPlayers_.find(guid); return it == randomPlayers_.end() ? 0 : it->second; }
    std::vector<LocalLfgAction> drainActions() { std::vector<LocalLfgAction> out; out.swap(actions_); return out; }

    // LFGMgr::JoinLfg for dungeons (the raid browser is not part of this).
    template<class LockOf>
    uint8_t join(const LocalLfgJoinRequest& r, uint64_t nowMs, LockOf lockOf,
                 std::map<uint64_t, std::map<uint32_t, uint32_t>>& lockMap) {
        lockMap.clear();
        const uint64_t gguid = r.group ? r.group : r.player;
        const auto* lfgGroup = r.group ? group(r.group) : nullptr;
        const bool isContinue = lfgGroup && lfg_.state(r.group) != LocalLfgState::FinishedDungeon && !lfgGroup->finished;
        LocalLfgDungeons dungeons = r.dungeons;
        if (isContinue) dungeons = {lfgGroup->dungeon & 0x00FFFFFF};
        uint8_t result = kLocalLfgJoinOk;
        switch (lfg_.state(gguid)) {
        case LocalLfgState::RoleCheck: if (r.group) lfg_.updateRoleCheck(r.group); break;
        case LocalLfgState::Queued: lfg_.leave(r.player, r.group); break;
        case LocalLfgState::Proposal: result = kLocalLfgJoinInternalError; break;
        default: break;
        }
        uint32_t rDungeonId = 0;
        bool isRaid = false, isDungeon = false;
        if (dungeons.empty()) result = result ? result : kLocalLfgJoinNotMeetReqs;
        for (auto it = dungeons.begin(); it != dungeons.end() && result == kLocalLfgJoinOk; ++it) {
            switch (localLfgDungeonType(*it)) {
            case kLocalLfgTypeRandom:
                if (dungeons.size() > 1) { result = kLocalLfgJoinDungeonInvalid; break; }
                rDungeonId = *dungeons.begin();
                [[fallthrough]];
            case kLocalLfgTypeHeroic: case kLocalLfgTypeDungeon:
                if (isRaid) result = kLocalLfgJoinMixedRaidDungeon;
                isDungeon = true;
                break;
            case kLocalLfgTypeRaid:
                if (isDungeon) result = kLocalLfgJoinMixedRaidDungeon;
                isRaid = true;
                break;
            default: result = kLocalLfgJoinDungeonInvalid; break;
            }
        }
        // The raid browser (LFG_STATE_RAIDBROWSER) is not hosted: a raid is no dungeon of this finder.
        if (isRaid && result == kLocalLfgJoinOk) result = kLocalLfgJoinDungeonInvalid;

        std::vector<uint64_t> players;
        const LocalLfgMemberFacts* self = nullptr;
        for (const auto& m : r.members) if (m.guid == r.player) self = &m;
        if (result == kLocalLfgJoinOk) {
            if (!self) result = kLocalLfgJoinInternalError;
            else if (self->inBattleground) result = kLocalLfgJoinUsingBgSystem;
            else if (self->deserter) result = kLocalLfgJoinDeserter;
            else if (r.group) {
                if (r.groupMembers > kLocalLfgGroupSize) result = kLocalLfgJoinTooMuchMembers;
                else {
                    size_t online = 0;
                    for (const auto& m : r.members) {
                        if (result != kLocalLfgJoinOk) break;
                        if (!m.online) continue;
                        if (m.deserter) result = kLocalLfgJoinPartyDeserter;
                        else if (m.inBattleground) result = kLocalLfgJoinUsingBgSystem;
                        ++online;
                        players.push_back(m.guid);
                    }
                    if (result == kLocalLfgJoinOk && online != r.groupMembers) result = kLocalLfgJoinDisconnected;
                }
            } else players.push_back(r.player);
            if (result == kLocalLfgJoinOk && !isContinue && rDungeonId) {
                if (self->randomCooldown) result = kLocalLfgJoinRandomCooldown;
                else if (r.group)
                    for (const auto& m : r.members) if (m.online && m.randomCooldown) { result = kLocalLfgJoinPartyRandomCooldown; break; }
            }
        }
        if (result == kLocalLfgJoinOk) {
            if (rDungeonId) dungeons = localLfgDungeonsByRandom(rDungeonId);
            if (!isContinue) {
                dungeons = localLfgCompatibleDungeons(dungeons, players, rDungeonId, lockOf, lockMap);
                if (dungeons.empty()) result = r.group ? kLocalLfgJoinPartyNotMeetReqs : kLocalLfgJoinNotMeetReqs;
            }
        }
        if (isContinue && r.groupMembers == kLocalLfgGroupSize) {
            dungeons = {lfgGroup->dungeon & 0x00FFFFFF};
            result = kLocalLfgJoinPartyNotMeetReqs;
        }
        if (result != kLocalLfgJoinOk) {
            if (!dungeons.empty()) lockMap.clear();
            actions_.push_back({LocalLfgActionKind::JoinResult, r.player, r.group, 0, 0, 0, 0, 0, result});
            return result;
        }
        comments_[r.player] = r.comment;
        const LocalLfgDungeons selected = rDungeonId ? LocalLfgDungeons{rDungeonId} : dungeons;
        if (r.group) {
            std::vector<uint64_t> members;
            for (const auto& m : r.members) members.push_back(m.guid);
            lfg_.joinGroup(r.group, r.player, members, r.roles, dungeons, isLfgGroup(r.group), nowMs, rDungeonId,
                           isContinue ? nullptr : &selected);
        } else {
            lfg_.joinPlayer(r.player, r.roles, dungeons, nowMs, isContinue ? nullptr : &selected);
            actions_.push_back({LocalLfgActionKind::JoinResult, r.player, 0, 0, 0, 0, 0, 0, kLocalLfgJoinOk});
        }
        return kLocalLfgJoinOk;
    }

    void leave(uint64_t player, uint64_t group = 0) { lfg_.leave(player, group); pump(0); }
    void chooseRoles(uint64_t group, uint64_t player, uint8_t roles) { lfg_.updateRoleCheck(group, player, roles); pump(0); }
    void answerProposal(uint32_t id, uint64_t player, bool accept, uint64_t nowMs) {
        lfg_.answerProposal(id, player, accept, nowMs);
        pump(nowMs);
    }

    // LFGMgr::Update plus the actions its events stand for.
    void update(uint64_t nowMs) { lfg_.update(nowMs); pump(nowMs); }

    // The realm made (or reused) the group of a successful proposal:
    // `currentGroup` maps each member to the party it was in before.
    void groupFormed(uint32_t proposalId, uint64_t gguid, const std::map<uint64_t, uint64_t>& previousGroup,
                     const std::map<uint64_t, size_t>& previousGroupSize) {
        const auto* p = lfg_.succeededProposal(proposalId);
        if (!p || !gguid) return;
        const auto* dungeon = localLfgDungeon(p->dungeon);
        auto& g = groups_[gguid];
        g.dungeon = dungeon ? dungeon->entry() : p->dungeon;
        g.leader = p->leader;
        g.finished = false;
        bool hasRandom = !p->group;
        for (const auto& [guid, pl] : p->players) {
            g.players.insert(guid);
            playerGroup_[guid] = gguid;
            if (!pl.group || pl.group != p->group) hasRandom = true;
            const auto prev = previousGroup.find(guid);
            const auto size = prev == previousGroup.end() ? previousGroupSize.end() : previousGroupSize.find(prev->second);
            randomPlayers_[guid] = size != previousGroupSize.end()
                ? uint8_t(size->second >= kLocalLfgGroupSize ? 0 : kLocalLfgGroupSize - size->second)
                : uint8_t(kLocalLfgGroupSize - 1);
        }
        if (hasRandom) g.luckOfTheDraw = true;
        lfg_.setState(gguid, LocalLfgState::Dungeon);
        // Teleport: the cooldown for a random queue, then into the dungeon.
        bool randomDungeon = false;
        for (const auto& [guid, pl] : p->players) {
            if (!p->isNew && pl.group == p->group) continue;   // already in the dungeon's group
            const auto& sel = lfg_.selectedDungeons(guid);
            if (randomDungeon || (!sel.empty() && localLfgDungeonType(*sel.begin()) == kLocalLfgTypeRandom)) {
                randomDungeon = true;
                actions_.push_back({LocalLfgActionKind::AddAura, guid, gguid, 0, kLocalLfgSpellDungeonCooldown});
            }
            actions_.push_back({LocalLfgActionKind::Teleport, guid, gguid, g.dungeon & 0x00FFFFFF});
        }
        lfg_.forgetSucceeded(proposalId);
    }

    // LFGMgr::TeleportPlayer's checks, in its order.
    static uint8_t teleportError(bool alive, bool falling, bool fatigue, bool inVehicle, bool inCombat) {
        if (!alive) return kLocalLfgTeleportPlayerDead;
        if (falling) return kLocalLfgTeleportFalling;
        if (fatigue) return kLocalLfgTeleportFatigue;
        if (inVehicle) return kLocalLfgTeleportInVehicle;
        if (inCombat) return kLocalLfgTeleportCombat;
        return kLocalLfgTeleportOk;
    }
    // CMSG_LFG_TELEPORT: in (out false) or out of the group's dungeon.
    uint8_t teleport(uint64_t player, bool out, bool alive, bool falling, bool fatigue, bool inVehicle, bool inCombat) {
        const uint64_t g = groupOf(player);
        const auto* data = group(g);
        if (!data || !localLfgDungeon(data->dungeon)) return kLocalLfgTeleportInvalidLocation;
        const uint8_t error = teleportError(alive, falling, fatigue, inVehicle, inCombat);
        if (error) return error;
        actions_.push_back({out ? LocalLfgActionKind::TeleportOut : LocalLfgActionKind::Teleport, player, g, data->dungeon & 0x00FFFFFF});
        return kLocalLfgTeleportOk;
    }

    // Map::UpdateEncounterState -> LFGMgr::FinishDungeon. `present` are the
    // members on the dungeon's map; `level` gives each one's level and
    // `firstDone` whether the daily first-run quest was already rewarded.
    template<class Level, class FirstDone>
    void finishDungeon(uint64_t gguid, uint32_t dungeonId, const std::set<uint64_t>& present, Level level, FirstDone firstDone) {
        auto it = groups_.find(gguid);
        if (it == groups_.end() || (it->second.dungeon & 0x00FFFFFF) != (dungeonId & 0x00FFFFFF)) return;
        if (lfg_.state(gguid) == LocalLfgState::FinishedDungeon || it->second.finished) return;
        it->second.finished = true;
        lfg_.setState(gguid, LocalLfgState::FinishedDungeon);
        for (const auto guid : it->second.players) {
            if (lfg_.state(guid) == LocalLfgState::FinishedDungeon) continue;
            const auto& sel = lfg_.selectedDungeons(guid);
            const uint32_t rDungeonId = sel.empty() ? 0 : *sel.begin();
            lfg_.setState(guid, LocalLfgState::FinishedDungeon);
            const auto* dungeon = localLfgDungeon(rDungeonId);
            if (!dungeon || (dungeon->type != kLocalLfgTypeRandom && !dungeon->seasonal)) continue;
            if (!present.count(guid)) continue;
            actions_.push_back({LocalLfgActionKind::RemoveAura, guid, gguid, 0, kLocalLfgSpellDungeonCooldown});
            const auto* reward = localLfgRandomReward(rDungeonId, level(guid));
            if (!reward || !reward->firstQuest) continue;
            uint32_t quest = reward->firstQuest;
            if (firstDone(guid, reward->firstQuest)) {
                if (!reward->otherQuest) continue;
                quest = reward->otherQuest;
            }
            actions_.push_back({LocalLfgActionKind::RewardQuest, guid, gguid, rDungeonId, 0, quest});
        }
    }

    // LFGGroupScript::OnRemoveMember for an LFG group. `kicked` is
    // GROUP_REMOVEMETHOD_KICK_LFG; `hasCooldown` the 71328 aura; `inDungeon`
    // whether the member stands on the group's dungeon map.
    void memberLeft(uint64_t gguid, uint64_t guid, bool kicked, bool hasCooldown, bool inDungeon) {
        auto it = groups_.find(gguid);
        lfg_.leave(guid);
        playerGroup_.erase(guid);
        if (it == groups_.end()) return;
        const bool finished = it->second.finished || lfg_.state(gguid) == LocalLfgState::FinishedDungeon;
        it->second.players.erase(guid);
        const size_t remaining = it->second.players.size();
        if (!finished && remaining) {
            if (it->second.leader == guid) it->second.leader = *it->second.players.begin();
            actions_.push_back({LocalLfgActionKind::OfferContinue, it->second.leader, gguid, it->second.dungeon & 0x00FFFFFF});
        }
        // DungeonFinder.CastDeserter (on by default).
        if (!kicked && !finished && hasCooldown && remaining >= kLocalLfgKickVotesNeeded)
            actions_.push_back({LocalLfgActionKind::AddAura, guid, gguid, 0, kLocalLfgSpellDungeonDeserter});
        if (inDungeon) actions_.push_back({LocalLfgActionKind::TeleportOut, guid, gguid, it->second.dungeon & 0x00FFFFFF});
        actions_.push_back({LocalLfgActionKind::RemoveAura, guid, gguid, 0, kLocalLfgSpellLuckOfTheDraw});
        if (remaining <= 1) disband(gguid);
    }
    void disband(uint64_t gguid) {
        auto it = groups_.find(gguid);
        if (it == groups_.end()) return;
        for (const auto p : it->second.players) playerGroup_.erase(p);
        groups_.erase(it);
        lfg_.setState(gguid, LocalLfgState::None);
    }
    // LFGPlayerScript::OnPlayerMapChanged: Luck of the Draw inside the group's dungeon.
    void mapChanged(uint64_t guid, uint32_t mapId) {
        const uint64_t g = groupOf(guid);
        const auto* data = group(g);
        const auto* dungeon = data ? localLfgDungeon(data->dungeon) : nullptr;
        if (dungeon && dungeon->map == mapId) {
            if (data->luckOfTheDraw) actions_.push_back({LocalLfgActionKind::AddAura, guid, g, 0, kLocalLfgSpellLuckOfTheDraw});
        } else actions_.push_back({LocalLfgActionKind::RemoveAura, guid, g, 0, kLocalLfgSpellLuckOfTheDraw});
    }

    // CMSG_LFG_SET_BOOT_VOTE: a kick vote needs kicks left in the group.
    bool initBoot(uint64_t gguid, uint64_t kicker, uint64_t victim, uint64_t nowMs) {
        auto it = groups_.find(gguid);
        if (it == groups_.end() || !it->second.kicksLeft || !it->second.players.count(kicker) ||
            !it->second.players.count(victim)) return false;
        std::vector<uint64_t> players(it->second.players.begin(), it->second.players.end());
        return lfg_.initBoot(gguid, kicker, victim, players, nowMs);
    }
    void voteBoot(uint64_t gguid, uint64_t guid, bool accept, uint64_t nowMs) { lfg_.voteBoot(gguid, guid, accept); pump(nowMs); }

private:
    void pump(uint64_t /*nowMs*/) {
        for (const auto& e : lfg_.drainEvents()) {
            switch (e.kind) {
            case LocalLfgEventKind::ProposalSucceeded: {
                const auto* p = lfg_.succeededProposal(e.proposal);
                if (!p) break;
                // MakeNewGroup: leader first, then tanks, healers and damage.
                LocalLfgAction a{LocalLfgActionKind::FormGroup, p->leader, p->group, p->dungeon};
                a.proposal = e.proposal;
                std::vector<uint64_t> tanks, healers, dps;
                if (p->leader && p->players.count(p->leader)) a.members.push_back(p->leader);
                for (const auto& [guid, pl] : p->players) {
                    if (guid == p->leader) continue;
                    if (pl.role & kLocalLfgRoleTank) tanks.push_back(guid);
                    else if (pl.role & kLocalLfgRoleHealer) healers.push_back(guid);
                    else dps.push_back(guid);
                }
                a.members.insert(a.members.end(), tanks.begin(), tanks.end());
                a.members.insert(a.members.end(), healers.begin(), healers.end());
                a.members.insert(a.members.end(), dps.begin(), dps.end());
                actions_.push_back(std::move(a));
                break;
            }
            case LocalLfgEventKind::ProposalFailed:
                if (e.declined) actions_.push_back({LocalLfgActionKind::AddAura, e.guid, e.group, 0,
                                                    kLocalLfgSpellDungeonCooldown, 0, kLocalLfgDeclineCooldownMs});
                break;
            case LocalLfgEventKind::BootPassed: {
                auto it = groups_.find(e.group);
                if (it != groups_.end() && it->second.kicksLeft) --it->second.kicksLeft;   // DecreaseKicksLeft
                actions_.push_back({LocalLfgActionKind::Kick, e.guid, e.group});
                break;
            }
            case LocalLfgEventKind::RoleCheckFailed: {
                LocalLfgAction a{LocalLfgActionKind::JoinResult, e.guid, e.group, 0, 0, 0, 0, 0, kLocalLfgJoinFailed};
                a.reason = e.reason;
                actions_.push_back(std::move(a));
                break;
            }
            case LocalLfgEventKind::RoleCheckFinished:
                actions_.push_back({LocalLfgActionKind::JoinResult, e.guid, e.group, 0, 0, 0, 0, 0, kLocalLfgJoinOk});
                break;
            default: break;
            }
        }
    }

    LocalLfg lfg_;
    std::map<uint64_t, GroupData> groups_;
    std::map<uint64_t, uint64_t> playerGroup_;
    std::map<uint64_t, std::string> comments_;
    std::map<uint64_t, uint8_t> randomPlayers_;
    std::vector<LocalLfgAction> actions_;
};

} // namespace wowee::game
