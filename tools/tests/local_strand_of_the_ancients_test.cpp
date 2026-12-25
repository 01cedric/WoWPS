#include "game/local_strand_of_the_ancients.hpp"

#include <cassert>
#include <cstdio>

using namespace wowee::game;

namespace {
size_t count(const std::vector<LocalSaEvent>& events, LocalSaEventKind kind) {
    size_t n = 0;
    for (const auto& e : events) n += e.kind == kind;
    return n;
}
// Ticks of 1 s (the host's update) for `ms`, collecting the events.
std::vector<LocalSaEvent> run(LocalStrandOfTheAncients& sa, uint32_t ms, uint32_t step = 1000) {
    std::vector<LocalSaEvent> all;
    for (uint32_t t = 0; t < ms && !sa.finished(); t += step) {
        assert(sa.advance(step));
        for (const auto& e : sa.drainEvents()) all.push_back(e);
    }
    return all;
}
void destroy(LocalStrandOfTheAncients& sa, LocalSaGateId gate) {
    const auto max = kLocalSaGates[size_t(gate)].intactNumHits + kLocalSaGates[size_t(gate)].damagedNumHits;
    assert(sa.damageGate(size_t(gate), max, sa.attackers()));
    assert(sa.gateState(gate) == LocalSaGateState::Destroyed);
}
// Warm-up to the first round's start.
void toRoundOne(LocalStrandOfTheAncients& sa) {
    const auto e = run(sa, kLocalSaWarmupMs);
    assert(count(e, LocalSaEventKind::ShipsStarted) == 1 && count(e, LocalSaEventKind::RoundStarted) == 1);
    assert(sa.status() == LocalSaStatus::RoundOne && sa.timerEnabled());
    sa.setInProgress(true);
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // Start: gates whole and locked, the beach the attackers', the rest the defenders'.
    {
        LocalStrandOfTheAncients sa;
        assert(!sa.start(0, LocalSaTeam::Alliance) && !sa.start(1, LocalSaTeam::Neutral));
        assert(sa.start(7, LocalSaTeam::Horde) && !sa.start(8, LocalSaTeam::Alliance));
        assert(sa.status() == LocalSaStatus::Warmup && sa.attackers() == LocalSaTeam::Horde);
        for (size_t i = 0; i < kLocalSaGateCount; ++i)
            assert(sa.gates()[i].health == kLocalSaGates[i].intactNumHits + kLocalSaGates[i].damagedNumHits && !sa.gates()[i].modifiable);
        assert(sa.gates()[size_t(LocalSaGateId::Green)].maxHealth == 11000 && sa.gates()[size_t(LocalSaGateId::Ancient)].maxHealth == 10000);
        assert(sa.graveyards()[0] == LocalSaTeam::Horde);
        for (size_t i = 1; i < kLocalSaGraveyardCount; ++i) assert(sa.graveyards()[i] == LocalSaTeam::Alliance);
        // The attackers board the boats alternately before the ships sail; the defenders stand in the courtyard.
        assert(sa.entrance(LocalSaTeam::Horde).x == kLocalSaEastBoatEntrance.x);
        assert(sa.entrance(LocalSaTeam::Horde).x == kLocalSaWestBoatEntrance.x);
        assert(sa.entrance(LocalSaTeam::Alliance).x == kLocalSaDefenderEntrance.x);
        // No damage in the warm-up: the gates are not modifiable.
        assert(!sa.damageGate(size_t(LocalSaGateId::Green), 5000, LocalSaTeam::Horde));
        auto e = run(sa, kLocalSaBoatStartMs);
        assert(count(e, LocalSaEventKind::ShipsStarted) == 1 && sa.shipsStarted());
        assert(sa.entrance(LocalSaTeam::Horde).x == kLocalSaBeachEntrance.x);
        e = run(sa, kLocalSaWarmupMs - kLocalSaBoatStartMs);
        assert(count(e, LocalSaEventKind::RoundStarted) == 1 && sa.status() == LocalSaStatus::RoundOne);
        assert(sa.gates()[size_t(LocalSaGateId::Green)].modifiable && sa.gates()[size_t(LocalSaGateId::Blue)].modifiable);
        assert(!sa.gates()[size_t(LocalSaGateId::Red)].modifiable && !sa.gates()[size_t(LocalSaGateId::Yellow)].modifiable);
        const auto t = sa.timer();
        assert(t[0] == 10 && t[1] == 0 && t[2] == 0);
        std::puts("PASS start: gates 11000/10000 locked in the warm-up, boats alternate, ships at 60 s, round one at 120 s");
    }
    // Gate damage: intact -> damaged at damagedNumHits, destroyed at 0; defenders and locked gates take nothing;
    // the ring chain unlocks the next gates; honor only for the first gate of a ring.
    {
        LocalStrandOfTheAncients sa;
        assert(sa.start(1, LocalSaTeam::Alliance));
        toRoundOne(sa);
        const auto green = size_t(LocalSaGateId::Green);
        assert(!sa.damageGate(green, 1000, LocalSaTeam::Horde)); // a defender's own gate
        assert(sa.damageGate(green, 1999, LocalSaTeam::Alliance) && sa.gateState(LocalSaGateId::Green) == LocalSaGateState::Ok);
        assert(sa.drainEvents().empty());
        assert(sa.damageGate(green, 1, LocalSaTeam::Alliance) && sa.gates()[green].health == 9000);
        auto e = sa.drainEvents();
        assert(e.size() == 1 && e[0].kind == LocalSaEventKind::GateDamaged && e[0].index == green);
        assert(!sa.damageGate(size_t(LocalSaGateId::Red), 1000, LocalSaTeam::Alliance)); // locked
        assert(!sa.canInteractWithFlag(LocalSaGraveyardId::Left));
        assert(sa.damageGate(green, 20000, LocalSaTeam::Alliance) && sa.gates()[green].health == 0);
        e = sa.drainEvents();
        assert(e.size() == 1 && e[0].kind == LocalSaEventKind::GateDestroyed && e[0].honor);
        assert(!sa.damageGate(green, 10, LocalSaTeam::Alliance)); // no double destruction
        assert(sa.gates()[size_t(LocalSaGateId::Red)].modifiable && sa.gates()[size_t(LocalSaGateId::Purple)].modifiable);
        assert(sa.canInteractWithFlag(LocalSaGraveyardId::Left) && sa.canInteractWithFlag(LocalSaGraveyardId::Right));
        assert(!sa.canInteractWithFlag(LocalSaGraveyardId::Central) && !sa.defenseOfTheAncients(LocalSaTeam::Horde));
        destroy(sa, LocalSaGateId::Blue);
        e = sa.drainEvents();
        assert(count(e, LocalSaEventKind::GateDamaged) == 0 && e.back().kind == LocalSaEventKind::GateDestroyed && !e.back().honor); // one blow: straight to destroyed
        destroy(sa, LocalSaGateId::Purple);
        assert(sa.drainEvents().back().honor && sa.canInteractWithFlag(LocalSaGraveyardId::Central));
        assert(sa.gates()[size_t(LocalSaGateId::Yellow)].modifiable && !sa.gates()[size_t(LocalSaGateId::Ancient)].modifiable);
        assert(!sa.canInteractWithRelic());
        destroy(sa, LocalSaGateId::Yellow);
        assert(sa.gates()[size_t(LocalSaGateId::Ancient)].modifiable && !sa.canInteractWithRelic());
        destroy(sa, LocalSaGateId::Ancient);
        assert(sa.canInteractWithRelic());
        std::puts("PASS gates: damaged at 9000, destroyed at 0, the ring chain, honor for a ring's first gate only");
    }
    // Graveyards: attackers only, once, at an interactable flag; the closest graveyard rule.
    {
        LocalStrandOfTheAncients sa;
        assert(sa.start(2, LocalSaTeam::Horde));
        toRoundOne(sa);
        assert(!sa.clickFlag(191307, LocalSaTeam::Horde)); // the gates stand
        destroy(sa, LocalSaGateId::Blue);
        sa.drainEvents();
        assert(!sa.clickFlag(191307, LocalSaTeam::Alliance)); // a defender
        assert(!sa.clickFlag(191309, LocalSaTeam::Horde));    // central needs the second ring
        assert(sa.clickFlag(191307, LocalSaTeam::Horde) && sa.graveyards()[size_t(LocalSaGraveyardId::Left)] == LocalSaTeam::Horde);
        auto e = sa.drainEvents();
        assert(e.size() == 1 && e[0].kind == LocalSaEventKind::GraveyardCaptured && e[0].index == size_t(LocalSaGraveyardId::Left));
        assert(!sa.clickFlag(191308, LocalSaTeam::Horde)); // already the attackers'
        std::array<LocalSaPosition, kLocalSaGraveyardCount> at{};
        at[0] = {1600, -100, 0, 0}; at[1] = {1000, -100, 0, 0}; at[2] = {1300, -150, 0, 0}; at[3] = {1300, 10, 0, 0}; at[4] = {1215, -65, 0, 0};
        assert(sa.closestGraveyard(LocalSaTeam::Horde, 1500, 0, at) == 0);   // the beach while x > 1400
        assert(sa.closestGraveyard(LocalSaTeam::Horde, 1300, 20, at) == 3);  // the captured left one
        assert(sa.closestGraveyard(LocalSaTeam::Alliance, 1290, 0, at) == 4 || sa.closestGraveyard(LocalSaTeam::Alliance, 1290, 0, at) == 2 ||
               sa.closestGraveyard(LocalSaTeam::Alliance, 1290, 0, at) == 1);
        // The reference's product of squares: a graveyard on the same X line is "at distance 0".
        assert(sa.closestGraveyard(LocalSaTeam::Alliance, 1000, 500, at) == 1);
        std::puts("PASS graveyards: attackers at an open flag once, beach east of x 1400, the reference's distance");
    }
    // Round one by the relic, round two by the timer: the shorter time wins.
    {
        LocalStrandOfTheAncients sa;
        assert(sa.start(3, LocalSaTeam::Alliance));
        toRoundOne(sa);
        run(sa, 300000); // five minutes
        for (const auto g : {LocalSaGateId::Green, LocalSaGateId::Red, LocalSaGateId::Yellow, LocalSaGateId::Ancient}) destroy(sa, g);
        assert(!sa.useRelic(LocalSaTeam::Horde) && sa.useRelic(LocalSaTeam::Alliance));
        auto e = run(sa, 1000);
        assert(count(e, LocalSaEventKind::RoundOneEnded) == 1 && count(e, LocalSaEventKind::EndOfRoundCast) == 0);
        assert(sa.rounds()[0].winner == LocalSaTeam::Alliance && sa.rounds()[0].timeMs == 301000);
        assert(sa.status() == LocalSaStatus::SecondWarmup && sa.attackers() == LocalSaTeam::Horde && !sa.timerEnabled());
        for (const auto& g : sa.gates()) assert(g.state == LocalSaGateState::Ok && !g.modifiable);
        assert(sa.graveyards()[0] == LocalSaTeam::Horde && sa.graveyards()[4] == LocalSaTeam::Alliance && !sa.shipsStarted());
        // The 5 s wait, then the one-minute text; the half-minute text; the start after 60 s.
        e = run(sa, 5000);
        assert(count(e, LocalSaEventKind::RoundTwoOneMinute) == 0);
        e = run(sa, 1000);
        assert(count(e, LocalSaEventKind::RoundTwoOneMinute) == 1 && sa.shipsStarted());
        e = run(sa, 59000);
        assert(count(e, LocalSaEventKind::RoundTwoHalfMinute) == 1 && count(e, LocalSaEventKind::RoundStarted) == 1);
        assert(sa.status() == LocalSaStatus::RoundTwo && sa.endRoundMs() == 301000 && sa.timerEnabled());
        // The second round's timer is round one's time; the defenders win round two with the full length.
        e = run(sa, 301000);
        assert(count(e, LocalSaEventKind::EndOfRoundCast) == 1 && count(e, LocalSaEventKind::MatchEnded) == 1);
        assert(sa.finished() && sa.rounds()[1].winner == LocalSaTeam::Alliance && sa.rounds()[1].timeMs == kLocalSaRoundMs);
        assert(sa.winner() == LocalSaTeam::Alliance && !sa.advance(1000));
        std::puts("PASS rounds: relic at 5:01 ends round one, attackers switch, 5 s + 60 s second warm-up, round two capped at 5:01");
    }
    // Both rounds on the timer: equal times, a draw. Round one on the timer counts as the attackers' (reference).
    {
        LocalStrandOfTheAncients sa;
        assert(sa.start(4, LocalSaTeam::Horde));
        toRoundOne(sa);
        auto e = run(sa, kLocalSaRoundMs);
        assert(count(e, LocalSaEventKind::EndOfRoundCast) == 1 && sa.rounds()[0].winner == LocalSaTeam::Horde &&
               sa.rounds()[0].timeMs == kLocalSaRoundMs);
        run(sa, 66000);
        assert(sa.status() == LocalSaStatus::RoundTwo && sa.endRoundMs() == kLocalSaRoundMs);
        run(sa, kLocalSaRoundMs);
        assert(sa.finished() && sa.winner() == LocalSaTeam::Neutral);
        std::puts("PASS rounds: two timed-out rounds are a draw");
    }
    // Round two by the relic faster than round one: the second attackers win at once.
    {
        LocalStrandOfTheAncients sa;
        assert(sa.start(5, LocalSaTeam::Alliance));
        toRoundOne(sa);
        run(sa, kLocalSaRoundMs);
        run(sa, 66000);
        assert(sa.status() == LocalSaStatus::RoundTwo && sa.attackers() == LocalSaTeam::Horde);
        // Not round one's in-progress flag: round two sets it itself.
        run(sa, 120000);
        for (const auto g : {LocalSaGateId::Blue, LocalSaGateId::Purple, LocalSaGateId::Yellow, LocalSaGateId::Ancient}) destroy(sa, g);
        assert(sa.useRelic(LocalSaTeam::Horde) && sa.finished() && sa.winner() == LocalSaTeam::Horde);
        assert(sa.rounds()[1].timeMs == 121000); // the warm-up's last tick already counted 1 s
        std::puts("PASS rounds: a faster relic in round two wins");
    }
    // Demolishers: a kill loses Not Even a Scratch for the attackers; 30 s after death they return.
    {
        LocalStrandOfTheAncients sa;
        assert(sa.start(6, LocalSaTeam::Alliance));
        toRoundOne(sa);
        assert(sa.notEvenAScratch(LocalSaTeam::Alliance));
        sa.demolisherKilled(2);
        assert(!sa.notEvenAScratch(LocalSaTeam::Alliance) && sa.notEvenAScratch(LocalSaTeam::Horde) && sa.demolisherDead(2));
        auto e = run(sa, 30000);
        assert(count(e, LocalSaEventKind::DemolisherRespawn) == 0);
        e = run(sa, 1000);
        assert(count(e, LocalSaEventKind::DemolisherRespawn) == 1 && e.back().index == 2 && !sa.demolisherDead(2));
        std::puts("PASS demolishers: Not Even a Scratch lost on a kill, respawn 30 s after the first dead update");
    }
    // Defender portals by the truncated X; the timer digits.
    {
        assert(localSaDefenderPortalDestination(1394.27f) == 0 && localSaDefenderPortalDestination(1065.26f) == 1 &&
               localSaDefenderPortalDestination(1468.38f) == 2 && localSaDefenderPortalDestination(1255.57f) == 3 &&
               localSaDefenderPortalDestination(1216.07f) == 4 && localSaDefenderPortalDestination(-5.f) == 0);
        assert(localSaFlagGraveyard(191305) == int(LocalSaGraveyardId::Right) && localSaFlagGraveyard(191311) == -1);
        LocalStrandOfTheAncients sa;
        assert(sa.start(9, LocalSaTeam::Alliance));
        toRoundOne(sa);
        run(sa, 125000);
        const auto t = sa.timer();
        assert(t[0] == 7 && t[1] == 5 && t[2] == 5);
        std::puts("PASS portals and timer: 1394/1065/1468/1255/1216, 7:55 after 2:05");
    }
    std::puts("local_strand_of_the_ancients_test: ok");
}
