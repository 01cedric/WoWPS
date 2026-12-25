#include "game/local_isle_of_conquest.hpp"
#include <cassert>
#include <cstdio>

using namespace wowee::game;

namespace {
bool has(const std::vector<LocalIcEvent>& events, LocalIcEventKind kind, uint8_t index = 255) {
    for (const auto& e : events) if (e.kind == kind && (index == 255 || e.index == index)) return true;
    return false;
}
}

// 4.947 the Isle of Conquest rules: banners and their minute, reinforcements, resources, gates, keeps and bosses.
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    LocalIsleOfConquest ic;
    assert(!ic.start(0) && ic.start(9) && ic.match() == 9);
    assert(ic.reinforcements()[0] == 300 && ic.reinforcements()[1] == 300);
    const auto refinery = size_t(LocalIcNodeId::Refinery), quarry = size_t(LocalIcNodeId::Quarry), docks = size_t(LocalIcNodeId::Docks),
               workshop = size_t(LocalIcNodeId::Workshop), keepA = size_t(LocalIcNodeId::GraveyardA), keepH = size_t(LocalIcNodeId::GraveyardH);
    assert(ic.nodes()[keepA].state == LocalIcNodeState::ControlledA && ic.nodes()[keepH].faction == LocalIcTeam::Horde);
    for (const auto& g : ic.gates()) assert(g.health == 600001 && g.state == LocalIcGateState::Ok);
    // Nothing happens before the start; a click in the preparation is refused.
    assert(!ic.advance(1000) && !ic.clickFlag(195343, LocalIcTeam::Alliance));
    assert(ic.setInProgress() && !ic.setInProgress());
    // The doors close after 20 s: every gate DAMAGED, its health untouched.
    assert(ic.advance(19999) && !ic.doorsClosed());
    assert(ic.advance(1) && ic.doorsClosed() && has(ic.drainEvents(), LocalIcEventKind::DoorsClosed));
    for (const auto& g : ic.gates()) assert(g.health == 600001 && g.state == LocalIcGateState::Damaged);
    std::puts("PASS doors close at 20 s");
    // The Alliance assaults the refinery: contested banner for a minute, then controlled.
    assert(ic.clickFlag(195343, LocalIcTeam::Alliance));
    auto events = ic.drainEvents();
    assert(has(events, LocalIcEventKind::NodeAssaulted, uint8_t(refinery)));
    assert(ic.nodes()[refinery].entry == 195340 && ic.nodes()[refinery].state == LocalIcNodeState::ConflictA && ic.nodes()[refinery].needChange);
    assert(!ic.clickFlag(195340, LocalIcTeam::Alliance)); // its own team
    assert(ic.advance(500) && has(ic.drainEvents(), LocalIcEventKind::ReviveRelocate, uint8_t(refinery)));
    assert(ic.advance(59499) && ic.nodes()[refinery].needChange);
    assert(ic.advance(1));
    events = ic.drainEvents();
    assert(has(events, LocalIcEventKind::NodeCaptured, uint8_t(refinery)) && ic.nodes()[refinery].state == LocalIcNodeState::ControlledA);
    assert(ic.nodes()[refinery].entry == 195339 && ic.teamBuffs(LocalIcTeam::Alliance) == std::vector<uint32_t>{kLocalIcOilRefinerySpell});
    std::puts("PASS refinery assault and capture after a minute");
    // The Horde assaults the controlled refinery (Horde contested), the Alliance defends it back at once.
    assert(ic.clickFlag(195339, LocalIcTeam::Horde) && ic.nodes()[refinery].state == LocalIcNodeState::ConflictH);
    assert(ic.nodes()[refinery].entry == 195342 && ic.nodes()[refinery].lastEntry == 195339);
    (void)ic.drainEvents();
    assert(ic.clickFlag(195342, LocalIcTeam::Alliance));
    events = ic.drainEvents();
    assert(has(events, LocalIcEventKind::NodeDefended, uint8_t(refinery)) && ic.nodes()[refinery].state == LocalIcNodeState::ControlledA);
    assert(!ic.nodes()[refinery].needChange && ic.nodes()[refinery].entry == 195339);
    std::puts("PASS assault and defence");
    // GetNextBanner's last branch: a counter-click on a first contested point brings back its neutral banner;
    // the state stays and the minute completes for the second team.
    assert(ic.clickFlag(195338, LocalIcTeam::Horde) && ic.nodes()[quarry].state == LocalIcNodeState::ConflictH);
    assert(ic.clickFlag(195337, LocalIcTeam::Alliance) && ic.nodes()[quarry].entry == 195338);
    assert(ic.nodes()[quarry].state == LocalIcNodeState::ConflictH && ic.nodes()[quarry].faction == LocalIcTeam::Alliance);
    (void)ic.drainEvents();
    assert(ic.advance(60000) && ic.nodes()[quarry].state == LocalIcNodeState::ControlledA && ic.nodes()[quarry].entry == 195334);
    assert(ic.resourceGlutAllowed(LocalIcTeam::Alliance) && !ic.resourceGlutAllowed(LocalIcTeam::Horde));
    std::puts("PASS GetNextBanner's previous-banner branch");
    // Resources every 45 s: +1 reinforcement for each controlled refinery and quarry.
    (void)ic.drainEvents();
    const auto before = ic.reinforcements()[0];
    uint32_t ticks = 0;
    for (int s = 0; s < 46; ++s) { (void)ic.advance(1000); for (const auto& e : ic.drainEvents()) ticks += e.kind == LocalIcEventKind::ResourceTick; }
    assert(ticks == 2 && ic.reinforcements()[0] == before + 2);
    std::puts("PASS resource tick");
    // The docks and the workshop: their vehicles' respawn checks while controlled.
    assert(ic.clickFlag(195133, LocalIcTeam::Horde) && ic.clickFlag(195157, LocalIcTeam::Horde));
    (void)ic.advance(60000);
    events = ic.drainEvents();
    assert(ic.nodes()[workshop].state == LocalIcNodeState::ControlledH && ic.nodes()[docks].state == LocalIcNodeState::ControlledH);
    (void)ic.advance(10000);
    events = ic.drainEvents();
    assert(has(events, LocalIcEventKind::WorkshopRespawnCheck) && !has(events, LocalIcEventKind::DocksRespawnCheck));
    std::puts("PASS workshop and docks timers");
    // Graveyards: the nearest held, settled point; otherwise the last resort.
    std::array<LocalIcPosition, kLocalIcNodeCount + 2> sites = kLocalIcSpiritGuides;
    assert(ic.closestGraveyard(LocalIcTeam::Horde, 700, -700, sites) == 1482); // the workshop
    assert(ic.closestGraveyard(LocalIcTeam::Alliance, 300, -850, sites) == 1485);  // the Alliance keep
    assert(ic.closestGraveyard(LocalIcTeam::Alliance, 1300, -830, sites) == 1483); // every held one beyond mindist 999999: the last resort
    std::puts("PASS graveyards");
    // Gates: a team cannot damage its own; the keep's banner opens when a gate falls; the bosses activate.
    const auto aFront = size_t(2);
    assert(!ic.damageGate(aFront, 1000, LocalIcTeam::Alliance) && !ic.clickFlag(195396, LocalIcTeam::Horde));
    assert(ic.damageGate(aFront, 600000, LocalIcTeam::Horde) && ic.gates()[aFront].health == 1);
    assert(ic.damageGate(aFront, 1000, LocalIcTeam::Horde) && ic.gateStatus(LocalIcGateId::AFront) == LocalIcGateState::Destroyed);
    assert(has(ic.drainEvents(), LocalIcEventKind::GateDestroyed, uint8_t(aFront)) && ic.bossesActive());
    assert(!ic.damageGate(aFront, 1, LocalIcTeam::Horde));
    assert(ic.clickFlag(195396, LocalIcTeam::Horde) && ic.nodes()[keepA].state == LocalIcNodeState::ConflictH);
    std::puts("PASS gates and keep banner");
    // Kills cost reinforcements; a boss ends the match.
    const auto pool = ic.reinforcements()[0];
    assert(ic.playerKilled(LocalIcTeam::Alliance, LocalIcTeam::Horde) && ic.reinforcements()[0] == pool - 1);
    assert(!ic.bossKilled(12345) && ic.bossKilled(kLocalIcAllianceBoss) && ic.finished() && ic.winner() == LocalIcTeam::Horde);
    events = ic.drainEvents();
    assert(has(events, LocalIcEventKind::MatchEnded) && events.back().boss);
    assert(!ic.advance(1000) && !ic.playerKilled(LocalIcTeam::Horde, LocalIcTeam::Alliance));
    // The last reinforcement.
    LocalIsleOfConquest out; assert(out.start(10) && out.setInProgress());
    for (int i = 0; i < 299; ++i) assert(out.playerKilled(LocalIcTeam::Horde, LocalIcTeam::Alliance) && !out.finished());
    assert(out.playerKilled(LocalIcTeam::Horde, LocalIcTeam::Alliance) && out.finished() && out.winner() == LocalIcTeam::Alliance);
    std::puts("PASS reinforcements and boss");
    std::puts("local_isle_of_conquest_test: ok");
    return 0;
}
