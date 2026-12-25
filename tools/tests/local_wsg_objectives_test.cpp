#include "local_bg_authority_fixture.hpp"
#include "game/local_wsg_objectives.hpp"
#include "game/local_wsg_rewards.hpp"
#include "game/local_wsg_static_spawns.hpp"
#include <iostream>
namespace {
void atFlag(Fixture& f,size_t owner,size_t side) {
    const auto* state=f.game.battlegroundObjectives(1);assert(state);
    const auto flag=state->flags[side].object;assert(flag.guid);
    auto& p=f.owners[owner];p.x=flag.x;p.y=flag.y;p.z=flag.z;p.orientation=flag.orientation;
}
void atCapture(Fixture& f,size_t owner,size_t side) {
    const auto volumes=authoredWsgCaptureVolumes();const auto& v=volumes[side];
    auto& p=f.owners[owner];p.x=v.x;p.y=v.y;p.z=v.z;
}
void atBuff(Fixture& f,size_t owner,size_t buff) {
    const auto* state=f.game.battlegroundObjectives(1);assert(state&&buff<state->buffs.size());
    const auto& object=state->buffs[buff].object;auto& p=f.owners[owner];
    p.x=object.x;p.y=object.y;p.z=object.z;p.orientation=object.orientation;
}
bool use(Fixture& f,size_t owner,uint64_t guid) {
    return f.game.execute(f.owners[owner],{LocalAction::UseBattlegroundFlag,guid,0},f.players,f.result);
}
const LocalPvpScoreRow& score(Fixture& f,size_t owner) {
    const auto* rows=f.game.pvpScores(1);assert(rows);
    const auto found=std::find_if(rows->begin(),rows->end(),[&](const auto& r){return r.guid==f.owners[owner].guid;});
    assert(found!=rows->end());return *found;
}
void configureRewards(Fixture& f,uint8_t maxLevel=80) {
    assert(f.game.configureBattlegroundRewards(1,maxLevel,f.result));
}
}
int main() {
    std::cout.setf(std::ios::unitbuf);
    {
        const auto valid=[](const auto& spawns) {
            return std::all_of(spawns.begin(),spawns.end(),[](const auto& spawn) {
                return spawn.entry&&std::isfinite(spawn.x)&&std::isfinite(spawn.y)&&
                    std::isfinite(spawn.z)&&std::isfinite(spawn.orientation)&&
                    spawn.x>0&&spawn.y>0;
            });
        };
        assert(valid(kLocalWsgBuffSpawns)&&valid(kLocalWsgGateSpawns));
        assert(kLocalWsgBuffSpawns[0].entry==179871&&kLocalWsgBuffSpawns[0].spell==23451);
        assert(kLocalWsgBuffSpawns[0].respawnMs==150000&&kLocalWsgBuffSpawns[2].respawnMs==20000&&
            kLocalWsgBuffSpawns[4].respawnMs==120000);
        assert(kLocalWsgBuffSpawns[2].entry==179904&&kLocalWsgBuffSpawns[2].spell==23493);
        assert(kLocalWsgBuffSpawns[4].entry==179905&&kLocalWsgBuffSpawns[4].spell==23505);
        assert(kLocalWsgGateSpawns[0].entry==179918&&kLocalWsgGateSpawns[9].entry==180322);
        std::cout<<"PASS pinned WSG source transform table: six buff and ten gate placements (data only)\n";
    }
    static_assert(localWsgBonusHonor(10,2)==31&&localWsgBonusHonor(19,2)==59&&
        localWsgBonusHonor(29,2)==90&&localWsgBonusHonor(39,2)==121&&
        localWsgBonusHonor(80,2)==248&&localWsgBonusHonor(80,4)==496);
    assert(localAddHonorPoints(74999,248)==75000&&localWsgBonusHonor(0,2)==0&&
        localWsgBonusHonor(81,2)==0&&localWsgBonusExperience(248,10)==1488&&
        localWsgBonusExperience(248,80)==0);
    for(unsigned level=1;level<=80;++level)for(unsigned kills=1;kills<=4;++kills)
        assert(localWsgBonusHonor(uint8_t(level),uint8_t(kills))==
            uint32_t(std::ceil(float(kills)*float(level)*1.55f)));
    {
        Fixture f(489,false,true);assert(!f.game.prepareBattlegroundObjectives(1,f.result));
        assert(!f.game.battlegroundObjectives(1)&&f.game.transientObjects().empty());
        std::cout<<"PASS WSG requires real object templates/capture geometry/recent-drop metadata; missing data fails closed\n";
    }
    {
        Fixture f(489,false,true,true);
        const auto* s=f.game.battlegroundObjectives(1);assert(s&&s->world==f.world&&s->flags[0].object.guid!=s->flags[1].object.guid);
        assert(f.game.transientObjects().size()==12); // Hidden buffs reserve capacity but are not published yet.
        for(size_t i=0;i<s->buffs.size();++i) {
            assert(s->buffs[i].object.guid&&s->buffs[i].spell==kLocalWsgBuffSpawns[i].spell);
            assert(s->buffs[i].respawnMs==kLocalWsgBuffSpawns[i].respawnMs&&!s->buffs[i].visible);
            assert(!f.game.battlegroundObjectVisible(s->buffs[i].object.guid,1));
        }
        for(size_t i=0;i<s->gates.size();++i) {
            assert(s->gates[i].visible&&s->gates[i].object.guid&&s->gates[i].object.mapId==489&&s->gates[i].object.instanceId==f.world);
            assert(s->gates[i].object.goState==((i<4||i==6||i==7)?1:255));
            assert(f.game.battlegroundObjectVisible(s->gates[i].object.guid,1));
            assert(!f.game.battlegroundObjectVisible(s->gates[i].object.guid,2));
        }
        const auto a=s->flags[0].object.guid,h=s->flags[1].object.guid;
        assert(f.game.prepareBattlegroundObjectives(1,f.result)&&f.game.battlegroundObjectives(1)->flags[0].object.guid==a);
        assert(!use(f,0,h));atFlag(f,0,0);assert(!use(f,0,a)); // Own base.
        atFlag(f,0,1);f.owners[0].mountSpellId=123;f.owners[0].attackTarget=f.owners[2].guid;
        assert(use(f,0,h)&&!f.owners[0].mountSpellId&&f.owners[0].attackTarget==f.owners[2].guid);
        assert(!use(f,0,h));assert(f.game.battlegroundObjectives(1)->flags[1].carrier==f.owners[0].guid);
        assert(f.game.transientObjects().size()==11&&score(f,0).flagCaptures==0);
        f.owners[0].attackTarget=0;atCapture(f,0,0);f.frames(1);
        assert(score(f,0).flagCaptures==1&&f.game.battlegroundObjectives(1)->captures[0]==1);
        assert(f.game.transientObjects().size()==12); // Four Alliance gates, two Horde doors, and six live buffs.
        f.frames(91);assert(f.game.transientObjects().size()==10);
        f.frames(1);assert(f.game.transientObjects().size()==12);
        assert(f.game.battlegroundObjectives(1)->flags[1].object.guid!=h&&!use(f,0,h));
        std::cout<<"PASS actual WSG host pickup with combat target, mount removal, stale GUID refusal, true capture volume, one score commit and23s fresh-object respawn\n";
    }
    {
        Fixture f(489,false,true,true);
        const auto* prepared=f.game.battlegroundObjectives(1);
        assert(prepared&&!prepared->activated&&f.game.transientObjects().size()==12);
        assert(f.game.setPvpMatchActive(1,false));f.frames(10);
        const auto* suspended=f.game.battlegroundObjectives(1);
        assert(suspended&&!suspended->activated&&f.game.transientObjects().size()==12);
        assert(f.game.setPvpMatchActive(1,true));f.frames(1);
        const auto* opened=f.game.battlegroundObjectives(1);assert(opened&&opened->activated);
        assert(opened->gates[0].visible&&opened->gates[0].object.goState==0);
        assert(opened->gates[3].visible&&opened->gates[3].object.goState==0);
        assert(!opened->gates[4].visible&&!opened->gates[5].visible);
        assert(opened->gates[6].visible&&opened->gates[6].object.goState==0&&opened->gates[6].despawnMs==4750);
        assert(opened->gates[7].visible&&opened->gates[7].object.goState==0&&opened->gates[7].despawnMs==4750);
        assert(std::all_of(opened->buffs.begin(),opened->buffs.end(),[](const auto& b){return b.visible;}));
        assert(!opened->gates[8].visible&&!opened->gates[9].visible&&f.game.transientObjects().size()==14);
        f.frames(18);assert(f.game.battlegroundObjectives(1)->gates[6].visible);
        f.frames(2);const auto* expired=f.game.battlegroundObjectives(1);
        assert(!expired->gates[6].visible&&!expired->gates[7].visible&&f.game.transientObjects().size()==12);
        assert(f.game.finishBattlegroundObjectives(1,2)&&f.game.transientObjects().empty());
        std::cout<<"PASS pinned WSG gate/buff spawn lifecycle: closed preparation, paused admission, buffs/doors appear at start, four immediate decor despawns, Horde doors despawn after5s, finish cleanup\n";
    }
    {
        Fixture f(489,false,true,true);
        atBuff(f,0,2);f.owners[0].phaseMask=2;f.frames(1);
        const auto* state=f.game.battlegroundObjectives(1);assert(state);
        assert(state->buffs[2].visible&&f.owners[0].statAuras.empty()); // Wrong phase cannot trigger.
        f.owners[0].phaseMask=state->buffs[2].phaseMask;f.frames(1);
        assert(!state->buffs[2].visible&&state->buffs[2].remainingMs==20000);
        assert(std::count_if(f.owners[0].statAuras.begin(),f.owners[0].statAuras.end(),
            [](const auto& aura){return aura.spellId==23493;})==1);
        atBuff(f,0,2);f.frames(79);assert(!state->buffs[2].visible);
        f.owners[0].x+=50;f.frames(1);assert(state->buffs[2].visible&&state->buffs[2].remainingMs==0);
        assert(std::none_of(f.owners[0].statAuras.begin(),f.owners[0].statAuras.end(),
            [](const auto& aura){return aura.spellId==23493;})); // The 10s aura naturally ends before its 20s trap respawn.
        std::cout<<"PASS authoritative WSG trap contact, phase rejection, supported timed aura application, single consumption and 20s respawn (synthetic spell profile)\n";
    }
    {
        Fixture f(489,false,true,true);configureRewards(f,80);
        f.owners[0].race=2;f.owners[0].honorPoints=74900;
        f.owners[1].race=1;f.owners[1].dead=true;f.owners[1].ghost=false;
        f.owners[1].health=0;f.owners[1].level=10;f.owners[1].xp=0;f.owners[1].xpToLevel=400;
        f.owners[1].mana=17;f.owners[1].maxMana=100;
        LocalFactionReputationBase alliance;alliance.factionId=890;alliance.raceMasks[0]=0x7ff;
        LocalFactionReputationBase horde;horde.factionId=889;horde.raceMasks[0]=0x7ff;
        assert(f.game.setFactionReputationBases({horde,alliance},f.result));
        atFlag(f,0,1);assert(use(f,0,f.game.battlegroundObjectives(1)->flags[1].object.guid));
        atCapture(f,0,0);f.frames(1);
        assert(f.owners[0].honorPoints==75000&&score(f,0).bonusHonor==248&&
            score(f,1).bonusHonor==248&&f.owners[1].dead&&!f.owners[1].ghost&&
            f.owners[1].health==0&&f.owners[1].mana==17&&f.owners[1].xp>0);
        assert(localReputationStanding(f.owners[0],889)>0&&localReputationStanding(f.owners[1],890)>0);
        assert(f.game.finishBattlegroundObjectives(1,0,f.players));
        assert(f.owners[0].honorPoints==75000&&score(f,0).bonusHonor==620&&score(f,1).bonusHonor==620&&
            score(f,2).bonusHonor==248);
        const auto xp=f.owners[1].xp;assert(f.game.finishBattlegroundObjectives(1,0,f.players));
        assert(f.owners[1].xp==xp&&score(f,1).bonusHonor==620);
        std::cout<<"PASS source-bracket WSG capture/end honor, host currency cap, host score, assigned-faction rep and dead-participant XP without resurrection; finish is idempotent\n";
    }
    {
        Fixture f(489,false,true,true);
        atFlag(f,0,1);const auto h=f.game.battlegroundObjectives(1)->flags[1].object.guid;assert(use(f,0,h));
        const auto death=f.owners[0];f.owners[2].x=death.x;f.owners[2].y=death.y;f.owners[2].z=death.z;
        f.kill(2,0);const auto* s=f.game.battlegroundObjectives(1);const auto drop=s->flags[1].object;
        assert(s->flags[1].phase==LocalWsgFlagPhase::Ground&&drop.entry==179786);
        assert(drop.x==death.x&&drop.y==death.y&&drop.z==death.z);
        assert(s->recentlyDropped.count(death.guid)&&score(f,0).flagCaptures==0);
        f.frames(12);
        assert(!f.owners[0].ghost && f.game.execute(f.owners[0],{LocalAction::Respawn},f.players,f.result));
        assert(f.owners[0].ghost&&f.owners[0].corpseX==death.x);
        assert(f.game.battlegroundObjectives(1)->flags[1].object.guid==drop.guid);
        atFlag(f,2,1);assert(use(f,2,drop.guid));
        assert(score(f,2).flagReturns==1&&!use(f,2,drop.guid));
        assert(f.game.battlegroundObjectives(1)->flags[1].phase==LocalWsgFlagPhase::Base);
        std::cout<<"PASS real lethal combat drops at authority death location before ghost transfer, own-ground return and replay-safe flag-return counter\n";
    }
    {
        Fixture f(489,false,true,true);atFlag(f,0,1);assert(use(f,0,f.game.battlegroundObjectives(1)->flags[1].object.guid));
        f.owners[0].positionRevision+=1;f.frames(1);
        const auto dropped=f.game.battlegroundObjectives(1)->flags[1].object;
        assert(dropped.guid&&f.game.battlegroundObjectives(1)->flags[1].phase==LocalWsgFlagPhase::Ground);
        atFlag(f,0,1);assert(!use(f,0,dropped.guid)); // Typed42792 policy, no fabricated gameplay cast.
        f.frames(12);assert(use(f,0,dropped.guid));
        assert(f.game.battlegroundObjectives(1)->flags[1].carrierPositionRevision==f.owners[0].positionRevision);
        f.players.erase(f.players.begin());f.frames(1); // Actual owner not in authority roster.
        assert(f.game.battlegroundObjectives(1)->flags[1].phase==LocalWsgFlagPhase::Ground);
        f.frames(39);assert(f.game.battlegroundObjectives(1)->flags[1].phase==LocalWsgFlagPhase::Ground);
        f.frames(1);assert(f.game.battlegroundObjectives(1)->flags[1].phase==LocalWsgFlagPhase::Base);
        assert(!score(f,0).flagCaptures&&!score(f,0).flagReturns);
        std::cout<<"PASS authority life-revision/offline drop, metadata-bound recent-drop refusal/expiry and10s fresh-base return without objective credit\n";
    }
    {
        Fixture f(489,false,true,true);
        for(unsigned count=1;count<=3;++count) {
            atFlag(f,0,1);assert(use(f,0,f.game.battlegroundObjectives(1)->flags[1].object.guid));
            atCapture(f,0,0);f.frames(1);
            assert(score(f,0).flagCaptures==count);
            if(count<3)f.frames(92);
        }
        const auto* state=f.game.battlegroundObjectives(1);
        assert(state->finished&&state->winner==0&&f.game.transientObjects().empty());
        const auto saved=*f.game.pvpScores(1);f.frames(100);assert(*f.game.pvpScores(1)==saved);
        assert(!use(f,0,localTransientObjectGuid(0x40000001)));
        std::cout<<"PASS actual three-capture host winner, finished object cleanup and no duplicate capture/score after result\n";
    }
    {
        Fixture f(489,false,true,true);atFlag(f,0,1);
        assert(use(f,0,f.game.battlegroundObjectives(1)->flags[1].object.guid));f.frames(3);
        const auto elapsed=f.game.battlegroundObjectives(1)->elapsedMs;
        const auto scores=*f.game.pvpScores(1);
        assert(f.game.setPvpMatchActive(1,false));f.frames(200);
        const auto* suspended=f.game.battlegroundObjectives(1);
        assert(!suspended->finished&&suspended->winner==2&&suspended->elapsedMs==elapsed);
        assert(suspended->flags[1].carrier==f.owners[0].guid&&*f.game.pvpScores(1)==scores);
        assert(f.game.setPvpMatchActive(1,true));f.frames(1);
        assert(!f.game.battlegroundObjectives(1)->finished&&f.game.battlegroundObjectives(1)->elapsedMs==elapsed+250);
        assert(f.game.finishBattlegroundObjectives(1,2));
        assert(f.game.battlegroundObjectives(1)->finished&&f.game.transientObjects().empty());
        assert(!f.game.battlegroundObjectives(1)->flags[1].carrier&&f.game.battlegroundObjectives(1)->recentlyDropped.empty());
        assert(f.game.finishBattlegroundObjectives(1,2)&&!f.game.finishBattlegroundObjectives(1,0));
        assert(!f.game.setPvpMatchActive(1,true));f.frames(4);
        assert(f.game.battlegroundObjectives(1)->finished&&f.game.transientObjects().empty());
        assert(*f.game.pvpScores(1)==scores&&!use(f,0,localTransientObjectGuid(0x40000001)));
        std::cout<<"PASS suspended combat authority does not fabricate a result/reset the WSG clock; explicit lifecycle finish cleans possession once without capture credit\n";
    }
    {
        Fixture f(489,false,true,true);f.frames(6000);
        const auto* s=f.game.battlegroundObjectives(1);assert(s->finished&&s->winner==2&&f.game.transientObjects().empty());
        std::cout<<"PASS pinned WSG 25-minute active timer (27-minute total minus preparation) ends neutral without captures\n";
    }
    {
        Fixture f(489,false,true,true);
        atFlag(f,0,1);assert(use(f,0,f.game.battlegroundObjectives(1)->flags[1].object.guid));
        atFlag(f,2,0);assert(use(f,2,f.game.battlegroundObjectives(1)->flags[0].object.guid));
        atCapture(f,0,0);f.frames(1);assert(!score(f,0).flagCaptures);
        auto& enemy=f.owners[2];enemy.x=f.owners[0].x;enemy.y=f.owners[0].y;enemy.z=f.owners[0].z;
        f.owners[1].x=enemy.x;f.owners[1].y=enemy.y;f.owners[1].z=enemy.z;
        f.kill(1,2);const auto ownDrop=f.game.battlegroundObjectives(1)->flags[0].object.guid;
        assert(ownDrop&&use(f,1,ownDrop));
        assert(score(f,1).flagReturns==1&&score(f,0).flagCaptures==1);
        assert(f.game.battlegroundObjectives(1)->captures[0]==1&&f.game.transientObjects().size()==12);
        std::cout<<"PASS both flags carried denies own-base capture; real death and teammate return trigger one immediate capture without extra frame/duplicate credit\n";
    }
    for(const bool tied:{false,true}) {
        Fixture f(489,false,true,true);
        configureRewards(f,29);
        atFlag(f,0,1);assert(use(f,0,f.game.battlegroundObjectives(1)->flags[1].object.guid));
        atCapture(f,0,0);f.frames(1);
        if(tied) {
            f.frames(92);atFlag(f,2,0);assert(use(f,2,f.game.battlegroundObjectives(1)->flags[0].object.guid));
            atCapture(f,2,1);f.frames(1);
        }
        f.frames(6000);const auto* state=f.game.battlegroundObjectives(1);
        assert(state->finished&&state->winner==(tied?1:0));
        assert(state->captures[0]==1&&state->captures[1]==(tied?1:0));
        assert(score(f,0).bonusHonor==(tied?180u:225u)&&
            score(f,2).bonusHonor==(tied?225u:90u));
        assert(!f.game.setPvpMatchActive(1,true)&&f.game.transientObjects().empty());
        std::cout<<"PASS pinned WSG 25-minute timeout selects committed score leader or last capture on a tie\n";
    }
    std::cout<<"PASS bounded actual WSG objective software producers; authored templates/volumes/spell metadata, not original visuals/DBC/PS4 or full WSG acceptance\n";
}
