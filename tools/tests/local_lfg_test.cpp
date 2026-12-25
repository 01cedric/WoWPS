#include "game/local_lfg.hpp"
#include <cassert>
#include <cstdio>

using namespace wowee::game;

namespace {
constexpr uint8_t T = kLocalLfgRoleTank, H = kLocalLfgRoleHealer, D = kLocalLfgRoleDamage, L = kLocalLfgRoleLeader;

void pump(LocalLfg& lfg, uint64_t now, int n = 12) { for (int i = 0; i < n; ++i) lfg.update(now); }

uint32_t createdProposal(LocalLfg& lfg) {
    uint32_t id = 0;
    for (const auto& e : lfg.drainEvents()) if (e.kind == LocalLfgEventKind::ProposalCreated) id = e.proposal;
    return id;
}

void joinFive(LocalLfg& lfg, uint64_t now, const LocalLfgDungeons& d = {261}) {
    assert(lfg.joinPlayer(1, T, d, now));
    assert(lfg.joinPlayer(2, H, d, now));
    assert(lfg.joinPlayer(3, D, d, now));
    assert(lfg.joinPlayer(4, D, d, now));
    assert(lfg.joinPlayer(5, D, d, now));
}
} // namespace

int main() {
    // CheckGroupRoles: one role each, 8 * tanks + 4 * healers + damage.
    {
        LocalLfgRoles r{{1, T}, {2, H}, {3, D}, {4, D}, {5, D}};
        assert(localLfgCheckGroupRoles(r) == 15);
        LocalLfgRoles multi{{1, T | H}, {2, T}, {3, D | H}};
        assert(localLfgCheckGroupRoles(multi) == 13);
        assert(multi[1] == H && multi[2] == T && multi[3] == D);
        LocalLfgRoles two{{1, T}, {2, T | L}};
        assert(localLfgCheckGroupRoles(two) == 0);
        LocalLfgRoles any{{1, T | H | D}};
        assert(localLfgCheckGroupRoles(any) == 8 && any[1] == T);
        LocalLfgRoles four{{1, D}, {2, D}, {3, D}, {4, D}};
        assert(localLfgCheckGroupRoles(four) == 0);
        LocalLfgRoles none{{1, L}};
        assert(localLfgCheckGroupRoles(none) == 0);
        LocalLfgRoles empty;
        assert(localLfgCheckGroupRoles(empty) == 0);
    }
    // Joining needs a role and a dungeon, and only once.
    {
        LocalLfg lfg;
        assert(!lfg.joinPlayer(1, L, {261}, 0));
        assert(!lfg.joinPlayer(1, T, {}, 0));
        assert(lfg.joinPlayer(1, T, {261}, 0) && lfg.state(1) == LocalLfgState::Queued);
        assert(!lfg.joinPlayer(1, T, {261}, 0));
        lfg.leave(1);
        assert(lfg.state(1) == LocalLfgState::None && !lfg.queued(1));
    }
    // Five singles make a proposal; everyone agrees and the group is made.
    {
        LocalLfg lfg;
        joinFive(lfg, 1000, {261, 262});
        pump(lfg, 1000);
        const uint32_t id = createdProposal(lfg);
        assert(id);
        const auto* p = lfg.proposal(id);
        assert(p && p->players.size() == 5 && p->isNew && (p->dungeon == 261 || p->dungeon == 262));
        assert(p->cancelMs == 1000 + kLocalLfgProposalMs && p->leader);
        for (uint64_t g = 1; g <= 5; ++g) assert(lfg.state(g) == LocalLfgState::Proposal && lfg.queued(g));
        for (uint64_t g = 1; g <= 4; ++g) lfg.answerProposal(id, g, true, 31000);
        assert(lfg.proposal(id) && lfg.drainEvents().empty());
        lfg.answerProposal(id, 5, true, 31000);
        assert(!lfg.proposal(id));
        const auto events = lfg.drainEvents();
        assert(events.size() == 1 && events[0].kind == LocalLfgEventKind::ProposalSucceeded);
        const auto* made = lfg.succeededProposal(id);
        assert(made && made->state == LocalLfgProposalState::Success);
        for (uint64_t g = 1; g <= 5; ++g) assert(lfg.state(g) == LocalLfgState::Dungeon && !lfg.queued(g));
        assert(made->players.at(1).role == T && made->players.at(2).role == H && made->players.at(3).role == D);
        // Wait time 30 s, recorded per role on the first selected dungeon.
        assert(lfg.waitTime(T, 261).time == 30 && lfg.waitTime(T, 261).number == 1);
        assert(lfg.waitTime(D, 261).number == 3 && lfg.waitTime(H, 262).number == 0);
    }
    // A decline removes that player (71328 for him), the others go back to the front.
    {
        LocalLfg lfg;
        joinFive(lfg, 0);
        pump(lfg, 0);
        const uint32_t id = createdProposal(lfg);
        assert(id);
        lfg.answerProposal(id, 1, true, 0);
        lfg.answerProposal(id, 4, false, 0);
        assert(!lfg.proposal(id));
        int failed = 0, requeued = 0;
        for (const auto& e : lfg.drainEvents()) {
            if (e.kind == LocalLfgEventKind::ProposalFailed) { ++failed; assert(e.guid == 4 && e.declined); }
            if (e.kind == LocalLfgEventKind::ProposalRequeued) ++requeued;
        }
        assert(failed == 1 && requeued == 4);
        assert(lfg.state(4) == LocalLfgState::None && !lfg.queued(4));
        for (uint64_t g : {1, 2, 3, 5}) assert(lfg.state(g) == LocalLfgState::Queued && lfg.queued(g));
        assert(lfg.joinPlayer(6, D, {261}, 0));
        pump(lfg, 0);
        const uint32_t again = createdProposal(lfg);
        assert(again && again != id && lfg.proposal(again)->players.count(6) && !lfg.proposal(again)->players.count(4));
    }
    // Nobody answering within 40 s: the silent ones leave the queue, the accepted stay.
    {
        LocalLfg lfg;
        joinFive(lfg, 0);
        pump(lfg, 0);
        const uint32_t id = createdProposal(lfg);
        lfg.answerProposal(id, 2, true, 0);
        lfg.answerProposal(id, 3, true, 0);
        lfg.update(kLocalLfgProposalMs);
        assert(lfg.proposal(id));
        lfg.update(kLocalLfgProposalMs + 1);
        assert(!lfg.proposal(id));
        assert(lfg.queued(2) && lfg.queued(3) && !lfg.queued(1) && !lfg.queued(4) && !lfg.queued(5));
        int declined = 0;
        for (const auto& e : lfg.drainEvents()) if (e.kind == LocalLfgEventKind::ProposalFailed && e.declined) ++declined;
        assert(declined == 3);
    }
    // Leaving during a proposal counts as a no.
    {
        LocalLfg lfg;
        joinFive(lfg, 0);
        pump(lfg, 0);
        const uint32_t id = createdProposal(lfg);
        lfg.leave(5);
        assert(!lfg.proposal(id) && lfg.state(5) == LocalLfgState::None && lfg.queued(1));
    }
    // A group: role check, then it joins the queue as one entry; its leader leads.
    {
        constexpr uint64_t G = 0x1F000000000001ull;
        LocalLfg lfg;
        assert(lfg.joinGroup(G, 10, {10, 11}, T | L, {261}, false, 0));
        assert(lfg.state(G) == LocalLfgState::RoleCheck && lfg.roleCheck(G));
        lfg.updateRoleCheck(G, 11, H);
        auto events = lfg.drainEvents();
        assert(events.size() == 1 && events[0].kind == LocalLfgEventKind::RoleCheckFinished);
        assert(lfg.state(G) == LocalLfgState::Queued && lfg.state(11) == LocalLfgState::Queued && lfg.queued(G));
        assert(lfg.joinPlayer(3, D, {261}, 0) && lfg.joinPlayer(4, D, {261}, 0) && lfg.joinPlayer(5, D, {261}, 0));
        pump(lfg, 0);
        const uint32_t id = createdProposal(lfg);
        assert(id);
        const auto* p = lfg.proposal(id);
        assert(p->leader == 10 && p->players.at(11).group == G && p->players.at(3).group == 0);
        // A new group: nobody auto-accepts.
        for (const auto& pl : p->players) assert(pl.second.accept == LocalLfgAnswer::Pending);
        // Two tanks fail the check, no answer in 45 s fails it too.
        LocalLfg wrong;
        assert(wrong.joinGroup(G, 10, {10, 11}, T, {261}, false, 0));
        wrong.updateRoleCheck(G, 11, T);
        events = wrong.drainEvents();
        assert(events.size() == 1 && events[0].reason == uint8_t(LocalLfgRoleCheckState::WrongRoles));
        assert(wrong.state(G) == LocalLfgState::None && wrong.state(10) == LocalLfgState::None);
        LocalLfg slow;
        assert(slow.joinGroup(G, 10, {10, 11}, T, {261}, false, 0));
        slow.update(kLocalLfgRoleCheckMs - 1);
        assert(slow.roleCheck(G));
        slow.update(kLocalLfgRoleCheckMs);
        events = slow.drainEvents();
        assert(!slow.roleCheck(G) && events.size() == 1 && events[0].reason == uint8_t(LocalLfgRoleCheckState::MissingRole));
        LocalLfg none;
        assert(none.joinGroup(G, 10, {10, 11}, T, {261}, false, 0));
        none.updateRoleCheck(G, 11, L);
        assert(none.drainEvents()[0].reason == uint8_t(LocalLfgRoleCheckState::NoRole));
        assert(!none.joinGroup(G, 10, {11, 12}, T, {261}, false, 0)); // the leader must be a member
    }
    // An LFG group refilling a slot: its members auto-accept.
    {
        constexpr uint64_t G = 0x1F000000000002ull;
        LocalLfg lfg;
        assert(lfg.joinGroup(G, 10, {10, 11, 12, 13}, T | L, {261}, true, 0));
        lfg.updateRoleCheck(G, 11, H);
        lfg.updateRoleCheck(G, 12, D);
        lfg.updateRoleCheck(G, 13, D);
        assert(lfg.joinPlayer(5, D, {261}, 0));
        pump(lfg, 0);
        const uint32_t id = createdProposal(lfg);
        const auto* p = lfg.proposal(id);
        assert(p && !p->isNew && p->group == G);
        assert(p->players.at(12).accept == LocalLfgAnswer::Agree && p->players.at(5).accept == LocalLfgAnswer::Pending);
        lfg.answerProposal(id, 5, true, 0);
        assert(!lfg.proposal(id) && lfg.state(G) == LocalLfgState::Dungeon);
    }
    // Ignores and dungeons without overlap keep players apart.
    {
        LocalLfg lfg;
        lfg.setIgnoreCheck([](uint64_t a, uint64_t b) { return (a == 4 && b == 5) || (a == 5 && b == 4); });
        joinFive(lfg, 0);
        pump(lfg, 0);
        assert(!createdProposal(lfg));
        LocalLfg apart;
        assert(apart.joinPlayer(1, T, {261}, 0) && apart.joinPlayer(2, H, {261}, 0) && apart.joinPlayer(3, D, {261}, 0));
        assert(apart.joinPlayer(4, D, {261}, 0) && apart.joinPlayer(5, D, {262}, 0));
        pump(apart, 0);
        assert(!createdProposal(apart));
        assert(apart.joinPlayer(6, D, {261, 262}, 0));
        pump(apart, 0);
        const uint32_t id = createdProposal(apart);
        assert(id && apart.proposal(id)->dungeon == 261 && !apart.proposal(id)->players.count(5));
    }
    // A full premade is its own proposal at once.
    {
        constexpr uint64_t G = 0x1F000000000003ull;
        LocalLfg lfg;
        assert(lfg.joinGroup(G, 1, {1, 2, 3, 4, 5}, T | L, {261}, false, 0));
        lfg.updateRoleCheck(G, 2, H | D);
        lfg.updateRoleCheck(G, 3, D);
        lfg.updateRoleCheck(G, 4, D);
        lfg.updateRoleCheck(G, 5, D | T);
        lfg.drainEvents();
        lfg.update(0);
        const uint32_t id = createdProposal(lfg);
        assert(id && lfg.proposal(id)->players.at(2).role == H && lfg.proposal(id)->players.at(5).role == D);
    }
    // Kick votes: three yes kick, three no keep, the victim is a no, two minutes at most.
    {
        constexpr uint64_t G = 0x1F000000000004ull;
        LocalLfg lfg;
        const std::vector<uint64_t> players{1, 2, 3, 4, 5};
        assert(lfg.initBoot(G, 1, 5, players, 0) && !lfg.initBoot(G, 2, 5, players, 0));
        assert(lfg.boot(G)->votes.at(5) == LocalLfgAnswer::Deny && lfg.boot(G)->votes.at(1) == LocalLfgAnswer::Agree);
        lfg.voteBoot(G, 2, true);
        lfg.voteBoot(G, 2, false); // no second vote
        assert(lfg.boot(G) && lfg.boot(G)->votes.at(2) == LocalLfgAnswer::Agree);
        lfg.voteBoot(G, 3, true);
        auto events = lfg.drainEvents();
        assert(!lfg.boot(G) && events.size() == 1 && events[0].kind == LocalLfgEventKind::BootPassed && events[0].guid == 5);
        assert(lfg.state(1) == LocalLfgState::Dungeon && lfg.state(G) == LocalLfgState::Dungeon);
        assert(lfg.initBoot(G, 1, 5, players, 0));
        lfg.voteBoot(G, 2, false);
        lfg.voteBoot(G, 3, false);
        events = lfg.drainEvents();
        assert(events.size() == 1 && events[0].kind == LocalLfgEventKind::BootFailed);
        assert(lfg.initBoot(G, 1, 5, players, 0));
        lfg.update(kLocalLfgBootMs);
        assert(lfg.boot(G));
        lfg.update(kLocalLfgBootMs + 1);
        assert(!lfg.boot(G) && lfg.drainEvents()[0].kind == LocalLfgEventKind::BootFailed);
    }
    // Two hours in the queue without a group ends the wait.
    {
        LocalLfg lfg;
        assert(lfg.joinPlayer(1, D, {261}, 0));
        pump(lfg, 0, 2);
        lfg.update(kLocalLfgQueueExpireMs);
        assert(lfg.queued(1));
        // The minute refresh put it back among the new entries: that update looks for groups first.
        pump(lfg, kLocalLfgQueueExpireMs + 1, 2);
        assert(!lfg.queued(1) && lfg.state(1) == LocalLfgState::None);
        assert(lfg.drainEvents().back().kind == LocalLfgEventKind::QueueExpired);
    }
    std::puts("local_lfg_test: ok");
    return 0;
}
