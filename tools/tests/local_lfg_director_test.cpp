#include "game/local_lfg_director.hpp"
#include <cassert>
#include <cstdio>

using namespace wowee::game;

namespace {
constexpr uint8_t T = kLocalLfgRoleTank, H = kLocalLfgRoleHealer, D = kLocalLfgRoleDamage, L = kLocalLfgRoleLeader;
constexpr uint64_t G = 0x1F00000000000001ull, NewGroup = 0x1F00000000000099ull;

auto noLocks = [](uint64_t, uint32_t) -> uint32_t { return 0; };

LocalLfgJoinRequest solo(uint64_t guid, uint8_t roles, LocalLfgDungeons d) {
    LocalLfgJoinRequest r;
    r.player = guid; r.roles = roles; r.dungeons = std::move(d);
    r.members = {{guid}};
    return r;
}

template<class F> size_t count(const std::vector<LocalLfgAction>& a, F f) { return size_t(std::count_if(a.begin(), a.end(), f)); }
} // namespace

int main() {
    std::map<uint64_t, std::map<uint32_t, uint32_t>> locks;
    // JoinLfg's checks.
    {
        LocalLfgDirector d;
        auto r = solo(1, D, {261, 6});   // a random with another dungeon
        assert(d.join(r, 0, noLocks, locks) == kLocalLfgJoinDungeonInvalid);
        r = solo(1, D, {46});            // Onyxia's Lair is a raid (type 2)
        assert(localLfgDungeonType(46) == kLocalLfgTypeRaid);
        assert(d.join(r, 0, noLocks, locks) == kLocalLfgJoinDungeonInvalid);
        r = solo(1, D, {6}); r.members[0].deserter = true;
        assert(d.join(r, 0, noLocks, locks) == kLocalLfgJoinDeserter);
        r = solo(1, D, {6}); r.members[0].inBattleground = true;
        assert(d.join(r, 0, noLocks, locks) == kLocalLfgJoinUsingBgSystem);
        r = solo(1, D, {258}); r.members[0].randomCooldown = true;
        assert(d.join(r, 0, noLocks, locks) == kLocalLfgJoinRandomCooldown);
        r = solo(1, D, {6}); r.members[0].randomCooldown = true;   // only a random queue cares
        auto tooHigh = [](uint64_t, uint32_t) -> uint32_t { return kLocalLfgLockTooHighLevel; };
        assert(d.join(r, 0, tooHigh, locks) == kLocalLfgJoinNotMeetReqs && locks.at(1).at(6) == kLocalLfgLockTooHighLevel);
        assert(d.join(r, 0, noLocks, locks) == kLocalLfgJoinOk && locks.empty());
        assert(d.queue().state(1) == LocalLfgState::Queued && d.queue().selectedDungeons(1) == LocalLfgDungeons{6});
        auto actions = d.drainActions();
        assert(count(actions, [](const auto& a) { return a.kind == LocalLfgActionKind::JoinResult && a.value; }) == 6);
        // A random join queues the expanded dungeons but keeps the random one selected.
        assert(d.join(solo(2, H, {258}), 0, noLocks, locks) == kLocalLfgJoinOk);
        assert(d.queue().selectedDungeons(2) == LocalLfgDungeons{258});
        // A party: too many members, a deserter, someone offline.
        LocalLfgJoinRequest p;
        p.player = 10; p.roles = T | L; p.dungeons = {6}; p.group = G;
        p.members = {{10}, {11}};
        p.groupMembers = 6;
        assert(d.join(p, 0, noLocks, locks) == kLocalLfgJoinTooMuchMembers);
        p.groupMembers = 2; p.members[1].deserter = true;
        assert(d.join(p, 0, noLocks, locks) == kLocalLfgJoinPartyDeserter);
        p.members[1].deserter = false; p.members[1].online = false;
        assert(d.join(p, 0, noLocks, locks) == kLocalLfgJoinDisconnected);
        p.members[1].online = true;
        auto lockedMember = [](uint64_t guid, uint32_t) -> uint32_t { return guid == 11 ? kLocalLfgLockTooLowLevel : 0; };
        assert(d.join(p, 0, lockedMember, locks) == kLocalLfgJoinPartyNotMeetReqs);
        assert(d.join(p, 0, noLocks, locks) == kLocalLfgJoinOk && d.queue().state(G) == LocalLfgState::RoleCheck);
        d.chooseRoles(G, 11, H);
        assert(d.queue().state(G) == LocalLfgState::Queued);
    }
    // Five players: a proposal, a group, the teleport and the reward.
    {
        LocalLfgDirector d;
        d.queue().setRandom([](uint32_t) { return 0u; });
        assert(d.join(solo(1, T, {261}), 0, noLocks, locks) == kLocalLfgJoinOk);
        assert(d.join(solo(2, H, {261}), 0, noLocks, locks) == kLocalLfgJoinOk);
        assert(d.join(solo(3, D, {261}), 0, noLocks, locks) == kLocalLfgJoinOk);
        assert(d.join(solo(4, D, {261}), 0, noLocks, locks) == kLocalLfgJoinOk);
        assert(d.join(solo(5, D, {261}), 0, noLocks, locks) == kLocalLfgJoinOk);
        d.drainActions();
        for (int i = 0; i < 12; ++i) d.update(1000);
        assert(d.queue().proposals().size() == 1);
        const uint32_t id = d.queue().proposals().begin()->first;
        const uint32_t dungeon = d.queue().proposals().begin()->second.dungeon;
        assert(localLfgDungeon(dungeon)->group == 4);
        for (uint64_t g = 1; g <= 5; ++g) d.answerProposal(id, g, true, 21000);
        auto actions = d.drainActions();
        assert(actions.size() == 1 && actions[0].kind == LocalLfgActionKind::FormGroup && actions[0].members.size() == 5);
        const auto& order = actions[0].members;
        const uint64_t leader = order[0];
        // Leader first, then the tank, healer and damage of the rest.
        std::vector<uint64_t> rest(order.begin() + 1, order.end());
        size_t tankAt = 99, healAt = 99, dpsAt = 0;
        for (size_t i = 0; i < rest.size(); ++i) {
            if (rest[i] == 1) tankAt = i;
            else if (rest[i] == 2) healAt = i;
            else dpsAt = std::max(dpsAt, i);
        }
        assert(leader == 1 || leader == 2 || tankAt < healAt || tankAt == 99 || healAt == 99);
        (void)dpsAt;
        d.groupFormed(actions[0].proposal, NewGroup, {}, {});
        actions = d.drainActions();
        assert(count(actions, [](const auto& a) { return a.kind == LocalLfgActionKind::Teleport; }) == 5);
        assert(count(actions, [](const auto& a) { return a.kind == LocalLfgActionKind::AddAura && a.spell == kLocalLfgSpellDungeonCooldown; }) == 5);
        const auto* group = d.group(NewGroup);
        assert(group && group->players.size() == 5 && group->luckOfTheDraw && group->kicksLeft == 3);
        assert(d.groupOf(3) == NewGroup && d.randomPlayersCount(3) == 4);
        // Luck of the Draw inside, not outside.
        const uint32_t map = localLfgDungeon(dungeon)->map;
        d.mapChanged(3, map);
        actions = d.drainActions();
        assert(actions.size() == 1 && actions[0].spell == kLocalLfgSpellLuckOfTheDraw && actions[0].kind == LocalLfgActionKind::AddAura);
        // Teleport rules.
        assert(d.teleport(3, false, false, false, false, false, false) == kLocalLfgTeleportPlayerDead);
        assert(d.teleport(3, false, true, false, false, false, true) == kLocalLfgTeleportCombat);
        assert(d.teleport(3, true, true, false, false, false, false) == kLocalLfgTeleportOk);
        assert(d.teleport(77, false, true, false, false, false, false) == kLocalLfgTeleportInvalidLocation);
        d.drainActions();
        // The last boss: the random reward, first run of the day and later ones.
        auto level = [](uint64_t) { return 80u; };
        auto firstDone = [](uint64_t guid, uint32_t) { return guid == 2; };
        d.finishDungeon(NewGroup, dungeon, {1, 2, 3, 4}, level, firstDone);
        actions = d.drainActions();
        assert(count(actions, [](const auto& a) { return a.kind == LocalLfgActionKind::RewardQuest && a.quest == 24790; }) == 3);
        assert(count(actions, [](const auto& a) { return a.kind == LocalLfgActionKind::RewardQuest && a.quest == 24791 && a.guid == 2; }) == 1);
        assert(count(actions, [](const auto& a) { return a.kind == LocalLfgActionKind::RemoveAura && a.spell == kLocalLfgSpellDungeonCooldown; }) == 4);
        d.finishDungeon(NewGroup, dungeon, {1, 2, 3, 4, 5}, level, firstDone);   // never twice
        assert(d.drainActions().empty());
        assert(d.queue().state(5) == LocalLfgState::FinishedDungeon);
        // Leaving after the end: no deserter, no offer to continue.
        d.memberLeft(NewGroup, 5, false, true, true);
        actions = d.drainActions();
        assert(!count(actions, [](const auto& a) { return a.spell == kLocalLfgSpellDungeonDeserter || a.kind == LocalLfgActionKind::OfferContinue; }));
        assert(count(actions, [](const auto& a) { return a.kind == LocalLfgActionKind::TeleportOut; }) == 1);
    }
    // Leaving early with the cooldown and three left: deserter, and the leader may refill.
    {
        LocalLfgDirector d;
        for (uint64_t g = 1; g <= 5; ++g) assert(d.join(solo(g, g == 1 ? T : g == 2 ? H : D, {258}), 0, noLocks, locks) == kLocalLfgJoinOk);
        for (int i = 0; i < 12; ++i) d.update(0);
        d.drainActions();
        const uint32_t id = d.queue().proposals().begin()->first;
        for (uint64_t g = 1; g <= 5; ++g) d.answerProposal(id, g, true, 0);
        const auto form = d.drainActions().at(0);
        d.groupFormed(form.proposal, NewGroup, {}, {});
        d.drainActions();
        const uint64_t leaver = form.members.back();
        d.memberLeft(NewGroup, leaver, false, true, true);
        auto actions = d.drainActions();
        assert(count(actions, [&](const auto& a) { return a.kind == LocalLfgActionKind::AddAura && a.spell == kLocalLfgSpellDungeonDeserter && a.guid == leaver; }) == 1);
        assert(count(actions, [](const auto& a) { return a.kind == LocalLfgActionKind::OfferContinue; }) == 1);
        // A kick vote: three yes kick, one kick fewer left.
        const auto* group = d.group(NewGroup);
        std::vector<uint64_t> left(group->players.begin(), group->players.end());
        assert(d.initBoot(NewGroup, left[0], left[1], 0));
        d.voteBoot(NewGroup, left[2], true, 0);
        d.voteBoot(NewGroup, left[3], true, 0);
        actions = d.drainActions();
        assert(actions.size() == 1 && actions[0].kind == LocalLfgActionKind::Kick && actions[0].guid == left[1]);
        assert(d.group(NewGroup)->kicksLeft == 2);
        d.memberLeft(NewGroup, left[1], true, true, false);   // kicked: no deserter
        actions = d.drainActions();
        assert(!count(actions, [](const auto& a) { return a.spell == kLocalLfgSpellDungeonDeserter; }));
        // Continuing: a group of four may only queue for its own dungeon, to fill the slot.
        LocalLfgJoinRequest p;
        p.player = left[0]; p.roles = T | L; p.dungeons = {6}; p.group = NewGroup;
        for (const auto g : d.group(NewGroup)->players) p.members.push_back({g});
        p.groupMembers = p.members.size();
        assert(p.groupMembers == 3);
        assert(d.join(p, 0, noLocks, locks) == kLocalLfgJoinOk);
        assert(d.queue().roleCheck(NewGroup)->dungeons == LocalLfgDungeons{d.group(NewGroup)->dungeon & 0x00FFFFFF});
    }
    // A declined proposal puts 71328 on the decliner for 150 s.
    {
        LocalLfgDirector d;
        for (uint64_t g = 1; g <= 5; ++g) assert(d.join(solo(g, g == 1 ? T : g == 2 ? H : D, {6}), 0, noLocks, locks) == kLocalLfgJoinOk);
        for (int i = 0; i < 12; ++i) d.update(0);
        d.drainActions();
        d.answerProposal(d.queue().proposals().begin()->first, 4, false, 0);
        const auto actions = d.drainActions();
        assert(actions.size() == 1 && actions[0].guid == 4 && actions[0].spell == kLocalLfgSpellDungeonCooldown &&
               actions[0].durationMs == kLocalLfgDeclineCooldownMs);
    }
    std::puts("local_lfg_director_test: ok");
    return 0;
}
