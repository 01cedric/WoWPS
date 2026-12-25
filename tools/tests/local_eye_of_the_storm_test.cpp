#include "game/local_eye_of_the_storm.hpp"
#include "game/local_eye_of_the_storm_snapshot.hpp"
#include "game/local_ey_graveyard_policy.hpp"
#include <vector>
#include <cassert>
#include <cstdio>
#include <limits>

using namespace wowee::game;

int main() {
    using Counts = LocalEyeOfTheStorm::Counts;
    const Counts none{};
    static_assert(kLocalEyTickPoints == std::array<uint32_t, 4>{1, 2, 5, 10});
    static_assert(kLocalEyFlagPoints == std::array<uint32_t, 4>{75, 85, 100, 500});
    // Tower radius: 50 yd plus both object sizes, nothing past it.
    for (size_t t = 0; t < kLocalEyTowerCount; ++t) {
        const auto& p = kLocalEyTowerCapPositions[t];
        assert(localEyWithinTowerRadius(p.x + 51.8f, p.y, p.z, t));
        assert(!localEyWithinTowerRadius(p.x + 52.0f, p.y, p.z, t));
        const auto& c = kLocalEyCaptureTriggers[t];
        assert(localEyWithinCaptureTrigger(c.x, c.y, c.z, t));
        assert(!localEyWithinCaptureTrigger(c.x + 9.0f, c.y, c.z, t));
    }
    assert(!localEyWithinTowerRadius(0, 0, 0, 4));
    assert(!localEyWithinTowerRadius(std::numeric_limits<float>::quiet_NaN(), 0, 0, 0));
    assert(localEyWithinCaptureTrigger(2043.96f, 1729.68f, 0.0f, 0)); // AC's Fel Reaver 2D hack

    LocalEyeOfTheStorm ey;
    assert(!ey.start(0));
    assert(ey.start(7));
    assert(!ey.start(8)); // a duplicate start keeps the match
    // The first tick and check run at the door opening; nothing is held, nothing scores.
    assert(ey.advance(0, none));
    assert(ey.score(LocalEyTeam::Alliance) == 0 && ey.towers()[0].bar == kLocalEyBarMiddle);

    // Four Alliance at the Fel Reaver: +4 a check, 50 -> 70 after five checks (the fifth at 8 s).
    Counts four{}; four[0] = {4, 0};
    assert(ey.advance(6000, four)); // checks at 2, 4, 6 s: 62
    assert(ey.towers()[0].bar == 62 && ey.towers()[0].owner == LocalEyTeam::Neutral);
    assert(ey.advance(2000, four)); // 66
    assert(ey.towers()[0].owner == LocalEyTeam::Neutral);
    assert(ey.advance(2000, four)); // 70: captured
    assert(ey.towers()[0].owner == LocalEyTeam::Alliance && ey.owned(LocalEyTeam::Alliance) == 1);
    auto events = ey.drainEvents();
    assert(events.size() == 1 && events[0].kind == LocalEyEventKind::TowerCaptured && events[0].tower == 0 &&
           events[0].team == LocalEyTeam::Alliance);
    // The tick at 10 s ran before the check: one tower now scores a point every 2 s.
    assert(ey.score(LocalEyTeam::Alliance) == 0);
    assert(ey.advance(2000, none));
    assert(ey.score(LocalEyTeam::Alliance) == 1);

    // More than five capturers move the bar by five at most; the bar stops at 100.
    Counts crowd{}; crowd[0] = {9, 0};
    assert(ey.advance(20000, crowd));
    assert(ey.towers()[0].bar == kLocalEyBarAlliance);
    // Seven Horde push it back: the tower is lost only in the neutral band (below 70).
    Counts horde{}; horde[0] = {0, 7};
    assert(ey.advance(2000, horde) && ey.towers()[0].bar == 95 && ey.towers()[0].owner == LocalEyTeam::Alliance);
    assert(ey.advance(12000, horde)); // 65: lost
    assert(ey.towers()[0].owner == LocalEyTeam::Neutral && ey.owned(LocalEyTeam::Alliance) == 0);
    events = ey.drainEvents();
    assert(events.size() == 1 && events[0].kind == LocalEyEventKind::TowerLost && events[0].team == LocalEyTeam::Alliance);
    assert(ey.advance(14000, horde)); // 30: Horde
    assert(ey.towers()[0].owner == LocalEyTeam::Horde && ey.owned(LocalEyTeam::Horde) == 1);
    ey.drainEvents();

    // The flag: picked, carried to a tower its team holds, 75 points at one tower.
    assert(!ey.captureFlag(0, LocalEyTeam::Horde));
    assert(ey.pickFlag(LocalEyTeam::Horde) && !ey.pickFlag(LocalEyTeam::Alliance));
    assert(!ey.captureFlag(1, LocalEyTeam::Horde)); // not held
    const uint32_t before = ey.score(LocalEyTeam::Horde);
    assert(ey.captureFlag(0, LocalEyTeam::Horde) == 75);
    assert(ey.score(LocalEyTeam::Horde) == before + 75 && !ey.flagAtBase() && ey.capturedFlagTower() == 0);
    assert(!ey.pickFlag(LocalEyTeam::Horde)); // nothing at the stand for 10 s
    assert(ey.advance(10000, none) && ey.flagAtBase());
    events = ey.drainEvents();
    assert(events.size() == 1 && events[0].kind == LocalEyEventKind::FlagRespawned);
    // Dropped: anyone may take it from the ground; untouched it returns after 10 s.
    assert(ey.pickFlag(LocalEyTeam::Alliance) && ey.dropFlag());
    assert(ey.flagState() == LocalEyFlagState::OnGround);
    assert(ey.pickFlag(LocalEyTeam::Horde) && ey.flagTeam() == LocalEyTeam::Horde && ey.dropFlag());
    assert(ey.advance(9999, none) && ey.flagState() == LocalEyFlagState::OnGround);
    assert(ey.advance(1, none) && ey.flagAtBase());
    events = ey.drainEvents();
    assert(events.size() == 1 && events[0].kind == LocalEyEventKind::FlagReturned);

    // Honor ticks every 260 resources, and the win at 1600.
    LocalEyeOfTheStorm win;
    assert(win.start(9, kLocalEyHonorTickNormal));
    Counts all{}; for (auto& c : all) c = {5, 0};
    assert(win.advance(16000, all)); // every tower Alliance at 8 s (4 checks of 5 + the opening)
    assert(win.owned(LocalEyTeam::Alliance) == 4);
    for (int i = 0; i < 200 && !win.finished(); ++i) assert(win.advance(2000, all));
    assert(win.finished() && win.winner() == LocalEyTeam::Alliance && win.score(LocalEyTeam::Alliance) == kLocalEyMaxTeamScore);
    assert(win.drainHonorTicks(LocalEyTeam::Alliance) == kLocalEyMaxTeamScore / kLocalEyHonorTickNormal);
    assert(win.drainHonorTicks(LocalEyTeam::Alliance) == 0 && !win.advance(2000, all));

    LocalEyeOfTheStorm early;
    assert(early.start(10));
    early.endPrematurely();
    assert(early.finished() && early.winner() == LocalEyTeam::Neutral);
    assert(!early.advance(std::numeric_limits<double>::infinity(), none));
    // 4.905 GetClosestGraveyard: the main graveyard unless a held tower's is strictly nearer (3D).
    struct Site { uint32_t id, mapId; float x, y, z; };
    std::vector<Site> sites = {{1103, 566, 0, 0, 0}, {1104, 566, 100, 0, 0}, {1105, 566, 50, 0, 0},
                               {1106, 566, 0, 50, 0}, {1107, 566, 0, 0, 50}, {1108, 566, 60, 60, 0}};
    LocalEyeOfTheStorm graves;
    assert(graves.start(11));
    assert(localEyNearestControlledGraveyard(graves, LocalEyTeam::Alliance, 49, 0, 0, sites) == 1103u);
    Counts fel{}; fel[0] = {5, 0};
    assert(graves.advance(10000, fel) && graves.towers()[0].owner == LocalEyTeam::Alliance);
    assert(localEyTowerSpiritGuideEntry(graves, 0) == 13116u && localEyTowerSpiritGuideEntry(graves, 1) == 0);
    assert(localEyNearestControlledGraveyard(graves, LocalEyTeam::Alliance, 49, 0, 0, sites) == 1105u);
    assert(localEyNearestControlledGraveyard(graves, LocalEyTeam::Horde, 49, 0, 0, sites) == 1104u);
    assert(localEyNearestControlledGraveyard(graves, LocalEyTeam::Alliance, 25, 0, 0, sites) == 1103u); // a tie keeps the main
    assert(!localEyNearestControlledGraveyard(graves, LocalEyTeam::Neutral, 0, 0, 0, sites));
    sites.push_back({1105, 566, 1, 1, 1});
    assert(!localEyNearestControlledGraveyard(graves, LocalEyTeam::Alliance, 0, 0, 0, sites)); // duplicate record
    // 4.904 the client view: an empty view is valid and has no world states; a running match shows
    // the towers, scores and the flag as BattlegroundEY::FillInitialWorldStates.
    const auto empty = localEmptyEyView(5, 1);
    assert(validLocalEyView(empty) && localEyWorldStates(empty).empty());
    LocalEyView view;
    view.owner = 5; view.match = 7; view.directorRevision = 1; view.profile = 3; view.map = kLocalEyeOfTheStormMap;
    view.instance = 2; view.positionRevision = 1; view.phase = 4;
    view.towers[0] = LocalEyTeam::Alliance; view.bars[0] = 90; view.owned = {1, 0}; view.score = {120, 75};
    assert(validLocalEyView(view));
    auto states = localEyWorldStates(view);
    assert(states.at(2752) == 1 && states.at(2753) == 0 && states.at(2749) == 120 && states.at(2750) == 75);
    assert(states.at(kLocalEyWorldStateTowerIds[0].alliance) == 1 && states.at(kLocalEyWorldStateTowerIds[0].uncontrolled) == 0);
    assert(states.at(kLocalEyWorldStateTowerIds[1].uncontrolled) == 1 && states.at(2757) == 1);
    auto bad = view; bad.bars[0] = 60; assert(!validLocalEyView(bad)); // held inside the neutral band
    bad = view; bad.owned = {0, 0}; assert(!validLocalEyView(bad));
    bad = view; bad.map = 529; assert(!validLocalEyView(bad));
    bad = view; bad.flagState = LocalEyFlagState::OnPlayer; bad.flagAtBase = true; assert(!validLocalEyView(bad));
    std::puts("local_eye_of_the_storm_test: ok");
    return 0;
}
