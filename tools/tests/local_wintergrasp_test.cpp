#include "game/local_wintergrasp.hpp"
#include <cassert>
#include <cstdio>

using namespace wowee::game;

namespace {
bool has(const std::vector<LocalWgEvent>& events, LocalWgEventKind kind) {
    for (const auto& e : events) if (e.kind == kind) return true;
    return false;
}
size_t towerIndex(size_t n) {
    size_t seen = 0;
    for (size_t i = 0; i < kLocalWgBuildingCount; ++i)
        if (kLocalWgBuildings[i].type == LocalWgBuildingType::Tower && seen++ == n) return i;
    return 0;
}
size_t typeIndex(LocalWgBuildingType type) {
    for (size_t i = 0; i < kLocalWgBuildingCount; ++i) if (kLocalWgBuildings[i].type == type) return i;
    return 0;
}
}

// 4.951 Wintergrasp's rules (Battlefield / BattlefieldWG of AzerothCore 4e80596).
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    LocalWintergrasp wg;
    assert(!wg.advance(1000));
    wg.setup(LocalWgTeam::Horde, 20u * 60u * 1000u);
    assert(wg.ready() && !wg.warTime() && wg.defender() == LocalWgTeam::Horde && wg.attacker() == LocalWgTeam::Alliance);
    // Between wars: the southern workshops (and their graveyards) are the attackers', the others the defenders'.
    assert(wg.workshops()[size_t(LocalWgWorkshopId::SE)].team == LocalWgTeam::Alliance && wg.workshops()[0].team == LocalWgTeam::Horde);
    assert(wg.graveyards()[size_t(LocalWgGraveyardId::WorkshopSW)] == LocalWgTeam::Alliance);
    assert(wg.graveyards()[size_t(LocalWgGraveyardId::Keep)] == LocalWgTeam::Horde && wg.graveyards()[size_t(LocalWgGraveyardId::Alliance)] == LocalWgTeam::Alliance);
    assert(wg.maxVehicles()[0] == 8 && wg.maxVehicles()[1] == 16);
    // Grouping 15 minutes before, the war at 0.
    assert(!wg.advance(5u * 60u * 1000u - 1) && !wg.grouping());
    assert(wg.advance(1) && wg.grouping() && has(wg.drainEvents(), LocalWgEventKind::GroupingStarted));
    assert(wg.advance(15u * 60u * 1000u) && wg.warTime() && wg.timer() == kLocalWgBattleMs);
    auto events = wg.drainEvents();
    assert(has(events, LocalWgEventKind::BattleStarted));
    assert(wg.intactTowersAtt() == 3 && wg.brokenTowersAtt() == 0);
    for (const auto& b : wg.buildings()) assert(b.health == b.maxHealth && b.state != LocalWgObjectState::None);
    assert(wg.buildings()[towerIndex(0)].team == LocalWgTeam::Alliance && wg.buildings()[towerIndex(0)].state == LocalWgObjectState::AllianceIntact);
    assert(wg.buildings()[0].team == LocalWgTeam::Horde && wg.buildings()[0].state == LocalWgObjectState::HordeIntact);
    std::puts("PASS clock, grouping and war start");
    // Joining: Recruit, the tower control stacks; promotions by kills.
    assert(wg.joinWar(1, LocalWgTeam::Alliance) == 3 && wg.joinWar(2, LocalWgTeam::Horde) == 0);
    for (int i = 0; i < 4; ++i) wg.promote(1);
    assert(wg.playerState(1)->rank == LocalWgRank::Recruit && wg.playerState(1)->stacks == 5);
    wg.promote(1);
    assert(wg.playerState(1)->rank == LocalWgRank::Corporal && wg.playerState(1)->stacks == 1);
    for (int i = 0; i < 5; ++i) wg.promote(1);
    assert(wg.playerState(1)->rank == LocalWgRank::Lieutenant);
    wg.promote(1); assert(wg.playerState(1)->rank == LocalWgRank::Lieutenant);
    std::puts("PASS ranks");
    // Tenacity: three Alliance against one Horde: +-8 stacks on the Horde.
    (void)wg.joinWar(3, LocalWgTeam::Alliance); (void)wg.joinWar(4, LocalWgTeam::Alliance);
    assert(wg.tenacityPassDue() && wg.updateTenacity() && wg.tenacity() == -8 && !wg.tenacityPassDue());
    events = wg.drainEvents();
    assert(events.back().kind == LocalWgEventKind::TenacityChanged && events.back().team == LocalWgTeam::Horde && events.back().value == 8);
    assert(LocalWintergrasp::honorBuff(8) == kLocalWgSpellGreatHonor && LocalWintergrasp::honorBuff(4) == 0 && LocalWintergrasp::honorBuff(20) == kLocalWgSpellGreatestHonor);
    std::puts("PASS tenacity");
    // A wall cannot be hurt by its owners; the attackers damage then destroy it.
    assert(!wg.damageBuilding(0, 1000, LocalWgTeam::Horde));
    assert(wg.damageBuilding(0, 50000, LocalWgTeam::Alliance) && wg.buildings()[0].state == LocalWgObjectState::HordeDamage);
    assert(wg.damageBuilding(0, 50000, LocalWgTeam::Alliance) && wg.buildings()[0].state == LocalWgObjectState::HordeDestroy);
    assert(!wg.damageBuilding(0, 1, LocalWgTeam::Alliance) && wg.brokenTowersAtt() == 0);
    // The southern towers are the attackers': the defenders break them; all three take ten minutes.
    const auto before = wg.timer();
    for (size_t n = 0; n < 3; ++n) {
        assert(wg.damageBuilding(towerIndex(n), 25000, LocalWgTeam::Horde) && wg.damagedTowersAtt() == 1);
        assert(wg.damageBuilding(towerIndex(n), 5000, LocalWgTeam::Horde));
    }
    assert(wg.brokenTowersAtt() == 3 && wg.intactTowersAtt() == 0 && wg.damagedTowersAtt() == 0);
    assert(wg.timer() == before - kLocalWgSouthTowersBonusMs && has(wg.drainEvents(), LocalWgEventKind::SouthTowersFallen));
    assert(wg.joinWar(5, LocalWgTeam::Horde) == 3 && wg.joinWar(6, LocalWgTeam::Alliance) == 0);
    std::puts("PASS buildings and southern towers");
    // A factory banner: the Alliance at the NE banner (Horde-held, -120) needs 217 s alone to pass +96 (80 % neutral).
    std::array<std::array<uint32_t, 2>, kLocalWgCapturableWorkshops> at{};
    at[0] = {1, 0};
    for (int s = 0; s < 216; ++s) (void)wg.advance(1000, at);
    assert(wg.workshops()[0].team == LocalWgTeam::Neutral && wg.graveyards()[0] == LocalWgTeam::Neutral);
    (void)wg.advance(1000, at);
    assert(wg.workshops()[0].team == LocalWgTeam::Alliance && wg.graveyards()[0] == LocalWgTeam::Alliance);
    assert(wg.maxVehicles()[0] == 12 && wg.maxVehicles()[1] == 12);
    assert(wg.vehicleBuilt(LocalWgTeam::Alliance) && wg.vehicles()[0] == 1);
    std::puts("PASS factory banner and vehicles");
    // The relic: not before the last door falls; then the attackers take the keep.
    assert(!wg.useRelic(LocalWgTeam::Alliance));
    const auto door = typeIndex(LocalWgBuildingType::DoorLast);
    assert(wg.damageBuilding(door, 30000, LocalWgTeam::Alliance) && wg.relicInteractable());
    assert(!wg.useRelic(LocalWgTeam::Horde) && wg.useRelic(LocalWgTeam::Alliance));
    events = wg.drainEvents();
    assert(has(events, LocalWgEventKind::BattleEnded) && events.back().attackerVictory && events.back().team == LocalWgTeam::Alliance);
    assert(!wg.warTime() && wg.defender() == LocalWgTeam::Alliance && wg.timer() == kLocalWgNoWarMs);
    for (const auto& b : wg.buildings()) assert(b.health == b.maxHealth);
    assert(wg.buildings()[0].team == LocalWgTeam::Alliance && wg.workshops()[size_t(LocalWgWorkshopId::SE)].team == LocalWgTeam::Horde);
    // The rewards as the reference reads its counters (relic: the defenders' "broken" count is the intact one).
    const auto won = wg.rewards(LocalWgTeam::Alliance, false);
    assert(won.size() == 2 && won[0].spellId == kLocalWgSpellEssence && won[1].spellId == kLocalWgSpellVictoryReward);
    const auto lost = wg.rewards(LocalWgTeam::Horde, false);
    assert(lost.size() == 2 && lost[0].spellId == kLocalWgSpellDefeatReward && lost[1].spellId == kLocalWgSpellDestroyedTower && lost[1].count == 3);
    std::puts("PASS relic, keep change and rewards");
    // World states.
    const auto ws = wg.worldStates(1000, {1, 2, 3, 4});
    const auto get = [&](uint32_t id) { for (const auto& [k, v] : ws) if (k == id) return int64_t(v); return int64_t(-1); };
    assert(get(kLocalWgWsDefender) == 0 && get(kLocalWgWsAttacker) == 1 && get(kLocalWgWsControl) == 2 && get(kLocalWgWsActive) == 1);
    assert(get(kLocalWgWsClock) == 1000 + 150 * 60 && get(kLocalWgWsIconActive) == 0 && get(3749) == int64_t(LocalWgObjectState::AllianceIntact));
    assert(get(3701) == int64_t(LocalWgObjectState::AllianceIntact) && get(kLocalWgWsHordeKeepCaptured) == 2);
    assert(ws.size() == 16 + kLocalWgBuildingCount + kLocalWgWorkshopCount);
    // The war ends by the clock: the defenders hold.
    (void)wg.advance(kLocalWgNoWarMs);
    assert(wg.warTime());
    (void)wg.advance(kLocalWgBattleMs);
    assert(!wg.warTime() && wg.defender() == LocalWgTeam::Alliance);
    assert(wg.closestGraveyard(LocalWgTeam::Alliance, 5140, 2180, 391) == int(LocalWgGraveyardId::Alliance));
    std::puts("local_wintergrasp_test: ok");
    return 0;
}
