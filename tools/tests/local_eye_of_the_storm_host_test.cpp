#include "local_bg_authority_fixture.hpp"
#include "game/local_eye_of_the_storm.hpp"

// 4.903 the Eye of the Storm host: objects, towers by capturers, the flag carried and captured,
// honor ticks, the carrier's drop on death and the main-graveyard release; 4.905 the tower spirit guides.
int main() {
    Fixture eye(kLocalEyeOfTheStormMap,false,true);
    assert(eye.game.prepareEyeOfTheStormObjectives(1,eye.result));
    assert(eye.game.prepareEyeOfTheStormObjectives(1,eye.result)); // idempotent
    assert(eye.game.prepareBattlegroundSpiritGuides(1,eye.result));
    assert(eye.game.configureBattlegroundRewards(1,80,eye.result));
    assert(!eye.game.configureBattlegroundRewards(1,70,eye.result));
    const auto* rules=eye.game.eyeOfTheStormObjectives(1);assert(rules&&rules->active());
    // The stand's flag, four neutral banners; no captured or dropped flag yet.
    auto views=eye.game.transientObjects();
    const auto count=[&](uint32_t entry){return std::count_if(views.begin(),views.end(),[&](const auto& v){return v.entry==entry;});};
    assert(count(kLocalEyFlagStandEntry)==1&&count(184382u)==4&&count(kLocalEyCapturedFlagEntry)==0&&count(kLocalEyDroppedFlagEntry)==0);
    uint64_t stand=0;for(const auto& v:views)if(v.entry==kLocalEyFlagStandEntry)stand=v.guid;

    // Both Alliance players hold the Fel Reaver: +2 a check from 50 -> 70 in ten checks (20 s).
    const auto& fr=kLocalEyTowerCapPositions[0];
    for(size_t i=0;i<2;++i){eye.owners[i].x=fr.x;eye.owners[i].y=fr.y;eye.owners[i].z=fr.z;}
    eye.frames(4*21);
    assert(rules->towers()[0].owner==LocalEyTeam::Alliance&&rules->owned(LocalEyTeam::Alliance)==1);
    views=eye.game.transientObjects();assert(count(184381u)==1&&count(184382u)==3);
    // 4.905 the captured tower's Alliance spirit guide at BG_EY_GRAVEYARD_FEL_REAVER, beside both main guides.
    const auto guides=[&](uint32_t entry){return std::count_if(eye.game.npcs().begin(),eye.game.npcs().end(),
        [&](const auto& n){return n.entry==entry&&n.mapId==kLocalEyeOfTheStormMap&&n.bgSpiritChannel&&!n.dead;});};
    assert(guides(13116)==2&&guides(13117)==1);

    // Player 1 takes the flag at the stand (10 yd) and carries it into the Fel Reaver's trigger.
    std::string text;auto& carrier=eye.owners[0];
    assert(!eye.game.useEyeOfTheStormFlag(carrier,stand,eye.players,text)); // too far
    carrier.x=kLocalEyFlagStand.x+5;carrier.y=kLocalEyFlagStand.y;carrier.z=kLocalEyFlagStand.z;
    assert(eye.game.useEyeOfTheStormFlag(carrier,stand,eye.players,text));
    assert(!eye.game.useEyeOfTheStormFlag(eye.owners[2],stand,eye.players,text));
    assert(rules->flagState()==LocalEyFlagState::OnPlayer&&rules->flagTeam()==LocalEyTeam::Alliance);
    const auto before=rules->score(LocalEyTeam::Alliance);
    const auto& trigger=kLocalEyCaptureTriggers[0];carrier.x=trigger.x;carrier.y=trigger.y;carrier.z=trigger.z;
    eye.frames(1);
    assert(rules->score(LocalEyTeam::Alliance)>=before+75&&!rules->flagAtBase()&&rules->capturedFlagTower()==0);
    views=eye.game.transientObjects();assert(count(kLocalEyCapturedFlagEntry)==1&&count(kLocalEyFlagStandEntry)==0);
    eye.frames(4*10+1);
    assert(rules->flagAtBase());

    // Taken again and dropped by the carrier's death: it lies where the carrier fell, then returns.
    views=eye.game.transientObjects();for(const auto& v:views)if(v.entry==kLocalEyFlagStandEntry)stand=v.guid;
    carrier.x=kLocalEyFlagStand.x;carrier.y=kLocalEyFlagStand.y;carrier.z=kLocalEyFlagStand.z;
    assert(eye.game.useEyeOfTheStormFlag(carrier,stand,eye.players,text));
    auto& killer=eye.owners[2];killer.x=carrier.x;killer.y=carrier.y;killer.z=carrier.z;
    eye.kill(2,0);
    assert(rules->flagState()==LocalEyFlagState::OnGround);
    views=eye.game.transientObjects();assert(count(kLocalEyDroppedFlagEntry)==1);
    eye.frames(4*10+1);
    assert(rules->flagAtBase());

    // 4.905 the Horde retakes the Fel Reaver: below 70 the tower is lost and its guide goes after half a second.
    eye.owners[1].x=kLocalEyFlagStand.x;eye.owners[1].y=kLocalEyFlagStand.y;eye.owners[1].z=kLocalEyFlagStand.z;
    for(size_t i=2;i<4;++i){eye.owners[i].x=fr.x;eye.owners[i].y=fr.y;eye.owners[i].z=fr.z;}
    eye.frames(4*40);
    assert(rules->towers()[0].owner!=LocalEyTeam::Alliance&&guides(13116)==1);

    // 4.906 a power-up at each tower; the one at the Blood Elf tower is taken and comes back later.
    const auto buffs=[&]{views=eye.game.transientObjects();return count(179871u)+count(179904u)+count(179905u);};
    assert(buffs()==4);
    auto& runner=eye.owners[1];const auto& be=kLocalEyBuffPositions[1];
    runner.x=be.x;runner.y=be.y;runner.z=be.z;eye.frames(1);
    assert(buffs()==3);
    runner.x=kLocalEyFlagStand.x;runner.y=kLocalEyFlagStand.y;runner.z=kLocalEyFlagStand.z;
    eye.frames(4*151);
    assert(buffs()==4);

    // Honor: a tick per 260 resources to the team, 80's bonus each (4.908: really paid to the EY members).
    for(size_t i=0;i<2;++i)if(!eye.owners[i].dead){eye.owners[i].x=fr.x;eye.owners[i].y=fr.y;eye.owners[i].z=fr.z;}
    for(size_t i=2;i<4;++i){eye.owners[i].x=kLocalEyFlagStand.x;eye.owners[i].y=kLocalEyFlagStand.y;eye.owners[i].z=kLocalEyFlagStand.z;}
    const auto honorBefore=eye.owners[1].honorPoints;
    for(unsigned i=0;i<4*1500&&rules->score(LocalEyTeam::Alliance)<520;++i)eye.frames(1);
    assert(rules->score(LocalEyTeam::Alliance)>=520&&eye.owners[1].honorPoints>honorBefore);
    std::cout<<"PASS EY host objects, tower capture by capturers, flag take/capture/respawn, drop on death and return\n";
    return 0;
}
