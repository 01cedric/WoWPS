#include "game/local_alterac_valley.hpp"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace wowee::game;

namespace {
size_t countKind(const std::vector<LocalAvEvent>& events, LocalAvEventKind kind) {
    return size_t(std::count_if(events.begin(), events.end(), [&](const auto& e) { return e.kind == kind; }));
}
}

int main() {
    constexpr auto A = LocalAvTeam::Alliance, H = LocalAvTeam::Horde, N = LocalAvTeam::Neutral;
    LocalAlteracValley av;
    assert(!av.start(0) && av.start(5) && !av.start(6));
    // ResetBGSubclass: the Alliance graves and towers, the Horde's, Snowfall neutral; 600 each.
    assert(av.score(A) == 600 && av.score(H) == 600);
    for (size_t i = 0; i < kLocalAvNodeCount; ++i) {
        const auto& n = av.nodes()[i];
        const auto expected = i <= 2 || (i >= 7 && i <= 10) ? A : i == 3 ? N : H;
        assert(n.owner == expected && n.totalOwner == expected && n.state == LocalAvNodeState::Controlled);
        assert(n.tower == (i >= 7));
    }

    // Snowfall: the first capture takes five minutes, a contested recap is another assault.
    assert(av.assault(kLocalAvSnowfall, A) && av.nodes()[3].timerMs == kLocalAvSnowfallFirstCaptureMs);
    assert(!av.assault(kLocalAvSnowfall, A));
    assert(av.defend(kLocalAvSnowfall, H) && av.nodes()[3].owner == H); // no total owner: an assault
    assert(av.nodes()[3].timerMs == kLocalAvSnowfallFirstCaptureMs);   // the previous owner was still neutral
    assert(av.advance(kLocalAvSnowfallFirstCaptureMs));
    assert(av.nodes()[3].state == LocalAvNodeState::Controlled && av.nodes()[3].totalOwner == H);
    auto events = av.drainEvents();
    assert(countKind(events, LocalAvEventKind::GraveyardTaken) == 1 && countKind(events, LocalAvEventKind::NodeAssaulted) == 2);

    // A graveyard: InitNode leaves the previous owner neutral, so AssaultNode gives the first assault of
    // every node BG_AV_SNOWFALL_FIRSTCAP; after a defence the previous owner is set and it is four minutes.
    assert(av.assault(1, H) && av.nodes()[1].timerMs == kLocalAvSnowfallFirstCaptureMs);
    assert(!av.assault(1, A) && !av.defend(1, H));
    assert(av.defend(1, A) && av.nodes()[1].state == LocalAvNodeState::Controlled && av.nodes()[1].owner == A);
    assert(av.assault(1, H) && av.nodes()[1].timerMs == kLocalAvCaptureMs);
    assert(av.defend(1, A));

    // A tower burns when its timer runs out: the defenders lose 75, the attackers get three kills' honor.
    assert(av.assault(7, H));
    av.drainRewards();
    assert(av.advance(kLocalAvSnowfallFirstCaptureMs - 1) && av.nodes()[7].state == LocalAvNodeState::Assaulted);
    assert(av.advance(1) && av.nodes()[7].state == LocalAvNodeState::Destroyed && av.score(A) == 525);
    auto rewards = av.drainRewards();
    assert(rewards.size() == 1 && rewards[0].team == H && rewards[0].kills == kLocalAvKillTower && rewards[0].reputation == 12);
    assert(!av.assault(7, A) && !av.defend(7, A)); // destroyed for good

    // Kills, a captain (-100, once), the mines' +1 every 45 s and their reclaim after 20 minutes.
    av.killPlayer(H); assert(av.score(H) == 599);
    assert(av.killCaptain(H) && !av.killCaptain(H) && av.score(H) == 499 && !av.captainAlive(H));
    assert(av.changeMineOwner(0, A) && !av.changeMineOwner(0, A));
    const auto before = av.score(A);
    assert(av.advance(45000) && av.score(A) == before + 1);
    assert(av.advance(1200000 - 45000) && av.mines()[0] == N);
    // The mine tick runs on its own 45 s clock: 26 or 27 ticks fall into the 20 minutes held.
    assert(av.score(A) >= before + 26 && av.score(A) <= before + 27);

    // Near lose under 120, the end at zero; the bonuses at the end.
    LocalAlteracValley end;
    assert(end.start(9, false, 125));
    end.killPlayer(A); end.killPlayer(A); end.killPlayer(A); end.killPlayer(A); end.killPlayer(A);
    end.killPlayer(A); // 119
    events = end.drainEvents();
    assert(countKind(events, LocalAvEventKind::NearLose) == 1);
    for (int i = 0; i < 119; ++i) end.killPlayer(A);
    assert(end.finished() && end.winner() == H && end.score(A) == 0);
    rewards = end.drainRewards();
    // Each side: four towers (2 kills, 12 rep each), three graveyards (12 each), a living captain (2 kills, 125).
    assert(rewards.size() == 2);
    for (const auto& r : rewards) assert(r.kills == 4 * 2 + 2 && r.reputation == 4 * 12 + 3 * 12 + 125);
    assert(!end.advance(1000) && !end.assault(0, H));

    // The general: the killers win with four kills' honor and the boss reputation.
    LocalAlteracValley boss;
    assert(boss.start(10, true));
    assert(boss.killBoss(H) && boss.finished() && boss.winner() == A);
    rewards = boss.drainRewards();
    assert(rewards[0].team == A && rewards[0].kills == kLocalAvKillBoss && rewards[0].reputation == 525);
    assert(rewards[1].team == A && rewards[1].kills == 4 + 4 * 2 + 2); // weekend +4, towers, captain
    assert(!boss.advance(std::numeric_limits<double>::quiet_NaN()));

    LocalAlteracValley early;
    assert(early.start(11));
    early.endPrematurely();
    assert(early.finished() && early.winner() == N && early.drainRewards().empty());
    std::puts("local_alterac_valley_test: ok");
    return 0;
}
