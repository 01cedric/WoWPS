#include "local_bg_authority_fixture.hpp"
#include "game/local_alterac_valley_data.hpp"

// 4.909 the Alterac Valley host: the fifteen node banners, assault and defence by click, a graveyard taken
// after its timer with its spirit guide, a tower burnt (-75, three kills' honor), a player kill (-1).
int main() {
    Fixture av(kLocalAlteracValleyMap,false,true);
    assert(av.game.prepareAlteracValleyObjectives(1,av.result));
    assert(av.game.prepareAlteracValleyObjectives(1,av.result)); // idempotent
    assert(av.game.prepareBattlegroundSpiritGuides(1,av.result));
    assert(av.game.configureBattlegroundRewards(1,80,av.result));
    assert(!av.game.configureBattlegroundRewards(1,70,av.result));
    const auto* rules=av.game.alteracValleyObjectives(1);assert(rules&&rules->active());
    auto views=av.game.transientObjects();
    const auto count=[&](uint32_t entry){return std::count_if(views.begin(),views.end(),[&](const auto& v){return v.entry==entry;});};
    const auto banner=[&](size_t node){
        views=av.game.transientObjects();const auto& pos=kLocalAvObjectPos[node];
        for(const auto& v:views)if(v.x==pos.x&&v.y==pos.y&&v.z==pos.z)return v;
        return LocalTransientObjectView{};
    };
    assert(count(178365u)==3&&count(178364u)==3&&count(178925u)==4&&count(178943u)==4&&count(180418u)==1);
    const auto guides=[&](uint32_t entry){return std::count_if(av.game.npcs().begin(),av.game.npcs().end(),
        [&](const auto& n){return n.entry==entry&&n.mapId==kLocalAlteracValleyMap&&n.bgSpiritChannel&&!n.dead;});};
    assert(guides(13116)==4&&guides(13117)==4); // three held graveyards each and the main guides

    // A player kill costs the victim's team one reinforcement.
    av.kill(0,3);
    assert(rules->score(LocalAvTeam::Horde)==599);

    // The Horde assaults the Stormpike Graveyard: its guide goes; the Alliance defends it back.
    auto& horde=av.owners[2];auto& alliance=av.owners[0];std::string text;
    const auto moveTo=[&](LocalRealmPlayer& p,size_t node){const auto& pos=kLocalAvObjectPos[node];p.x=pos.x+1;p.y=pos.y;p.z=pos.z;};
    moveTo(horde,1);
    assert(av.game.useAlteracValleyBanner(horde,banner(1).guid,av.players,text));
    assert(banner(1).entry==179287u&&rules->nodes()[1].state==LocalAvNodeState::Assaulted);
    av.frames(3);
    assert(guides(13116)==3);
    assert(!av.game.useAlteracValleyBanner(horde,banner(1).guid,av.players,text)); // its own assault
    moveTo(alliance,1);
    assert(av.game.useAlteracValleyBanner(alliance,banner(1).guid,av.players,text));
    assert(banner(1).entry==178365u&&guides(13116)==4);
    // Assaulted again: four minutes now, then the Horde holds it with its own guide.
    assert(av.game.useAlteracValleyBanner(horde,banner(1).guid,av.players,text));
    assert(rules->nodes()[1].timerMs==kLocalAvCaptureMs);
    alliance.x=alliance.y=alliance.z=0;
    av.frames(4*241);
    assert(rules->nodes()[1].owner==LocalAvTeam::Horde&&rules->nodes()[1].state==LocalAvNodeState::Controlled);
    assert(banner(1).entry==178364u&&guides(13117)==5&&guides(13116)==3);

    // Dun Baldar South burns: -75 for the Alliance, honor for the Horde.
    moveTo(horde,7);
    const auto honor=horde.honorPoints;
    assert(av.game.useAlteracValleyBanner(horde,banner(7).guid,av.players,text));
    assert(banner(7).entry==179435u);
    av.frames(4*301);
    assert(rules->nodes()[7].state==LocalAvNodeState::Destroyed&&!banner(7).guid);
    assert(rules->score(LocalAvTeam::Alliance)==525&&horde.honorPoints>honor);

    // The score rows count graveyards and towers apart.
    const auto* world=&av.game.pvpInstances().front();assert(world->mapId==kLocalAlteracValleyMap);
    const auto row=[&](uint64_t guid){return *std::find_if(world->scores.begin(),world->scores.end(),[&](const auto& r){return r.guid==guid;});};
    assert(row(horde.guid).flagCaptures==2&&row(horde.guid).towersAssaulted==1&&row(alliance.guid).flagReturns==1);

    assert(av.game.finishBattlegroundObjectives(1,2,av.players)&&rules->finished());
    // 4.911 HandleKillUnit: Captain Galvangar costs the Horde 100, Vanndar's death wins the match for the Horde.
    {
        Fixture leaders(kLocalAlteracValleyMap,false,true);
        assert(leaders.game.prepareAlteracValleyObjectives(1,leaders.result));
        assert(leaders.game.configureBattlegroundRewards(1,80,leaders.result));
        const auto* state=leaders.game.alteracValleyObjectives(1);
        const auto leader=[&](uint64_t guid,uint32_t entry){
            LocalRealmNpc n=rewardNpc(guid,0);n.entry=entry;n.mapId=kLocalAlteracValleyMap;n.instanceId=leaders.world;return n;};
        rewardKill(leaders.game,leaders.owners[0],leaders.players,leader(0xF130000000000101ull,11947u));
        assert(state->score(LocalAvTeam::Horde)==500&&!state->captainAlive(LocalAvTeam::Horde));
        const auto honor=leaders.owners[2].honorPoints;
        rewardKill(leaders.game,leaders.owners[2],leaders.players,leader(0xF130000000000102ull,11948u));
        assert(state->finished()&&state->winner()==LocalAvTeam::Horde);
        leaders.frames(1);
        assert(leaders.owners[2].honorPoints>honor);
    }
    // 4.912 the Irondeep Mine: Morloch stands for nobody; killed by the Alliance, the mine and its boss change.
    {
        Fixture mines(kLocalAlteracValleyMap,false,true);
        assert(mines.game.prepareAlteracValleyObjectives(1,mines.result));
        assert(mines.game.prepareBattlegroundSpiritGuides(1,mines.result));
        assert(mines.game.configureBattlegroundRewards(1,80,mines.result));
        const auto* state=mines.game.alteracValleyObjectives(1);
        const auto boss=[&](uint32_t entry){return std::find_if(mines.game.npcs().begin(),mines.game.npcs().end(),
            [&](const auto& n){return n.entry==entry&&n.mapId==kLocalAlteracValleyMap&&!n.dead;});};
        assert(boss(11657u)!=mines.game.npcs().end()&&boss(11677u)!=mines.game.npcs().end());
        auto& killer=mines.owners[0];const auto morloch=*boss(11657u);
        killer.x=morloch.x;killer.y=morloch.y;killer.z=morloch.z;killer.globalCooldownMs=0;killer.cooldowns.clear();
        assert(mines.game.execute(killer,{LocalAction::CastSpell,morloch.guid,1},mines.players,mines.result));
        assert(state->mines()[0]==LocalAvTeam::Alliance);
        mines.frames(1);
        assert(boss(13078u)!=mines.game.npcs().end()&&boss(11657u)==mines.game.npcs().end());
        const auto& scores=mines.game.pvpInstances().front().scores;
        assert(std::find_if(scores.begin(),scores.end(),[&](const auto& r){return r.guid==killer.guid;})->minesCaptured==1);
        const auto before=state->score(LocalAvTeam::Alliance);
        mines.frames(4*46);
        assert(state->score(LocalAvTeam::Alliance)>=before+1);
    }
    std::cout<<"PASS AV host banners, assault/defence, graveyard capture with guides, tower burn, reinforcements, captain, general and mine capture\n";
    return 0;
}
