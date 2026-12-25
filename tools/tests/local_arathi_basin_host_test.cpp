#include "local_bg_authority_fixture.hpp"
#include "game/local_arathi_basin.hpp"
#include "game/local_ab_spirit_guide_layout.hpp"
#include "game/local_ab_rewards.hpp"

int main() {
    {
        Fixture missingRewards(kLocalArathiBasinMap,false,true);
        assert(missingRewards.game.prepareArathiBasinObjectives(1,missingRewards.result));
        assert(missingRewards.game.setFactionReputationBases({},missingRewards.result));
        assert(!missingRewards.game.configureBattlegroundRewards(1,80,missingRewards.result));
        auto factions=authoredAbReputationBases();factions.pop_back();
        assert(missingRewards.game.setFactionReputationBases(factions,missingRewards.result));
        assert(!missingRewards.game.configureBattlegroundRewards(1,80,missingRewards.result));
        assert(missingRewards.game.setFactionReputationBases(authoredAbReputationBases(),missingRewards.result));
        assert(missingRewards.game.configureBattlegroundRewards(1,80,missingRewards.result));
        assert(!missingRewards.game.setFactionReputationBases({},missingRewards.result));
        assert(missingRewards.game.factionReputationBases().size()==2);
        assert(!missingRewards.game.setFactionReputationBases(factions,missingRewards.result));
        assert(missingRewards.game.factionReputationBases().size()==2);
        factions=authoredAbReputationBases();factions.erase(factions.begin());
        assert(!missingRewards.game.setFactionReputationBases(factions,missingRewards.result));
        const auto& retained=missingRewards.game.factionReputationBases();
        assert(retained.size()==2&&retained[0].factionId==509&&retained[1].factionId==510);
        factions=authoredAbReputationBases();factions[0].base[0]=100;
        assert(missingRewards.game.setFactionReputationBases(factions,missingRewards.result));
        assert(missingRewards.game.factionReputationBases()[0].base[0]==100);
        assert(missingRewards.game.setFactionReputationBases(authoredAbReputationBases(),missingRewards.result));
        for(const auto& owner:missingRewards.owners)assert(!owner.honorPoints);
        assert(!missingRewards.game.releasePvpInstance(1,missingRewards.players,missingRewards.result));
        assert(!missingRewards.game.setFactionReputationBases({},missingRewards.result));
        for(auto& owner:missingRewards.owners){owner.mapId=0;owner.instanceId=0;}
        assert(missingRewards.game.releasePvpInstance(1,missingRewards.players,missingRewards.result));
        assert(missingRewards.game.setFactionReputationBases({},missingRewards.result));
        std::cout<<"PASS actual AB reward faction admission/recovery and atomic incomplete hot-replacement refusal, complete replacement accepted without phantom awards\n";
    }
    {
        Fixture xp(kLocalArathiBasinMap,false,true);
        for(auto& owner:xp.owners){owner.level=19;owner.xp=0;owner.xpToLevel=36200;owner.honorPoints=0;}
        assert(xp.game.prepareArathiBasinObjectives(1,xp.result));
        assert(xp.game.configureBattlegroundRewards(1,19,xp.result));
        for(size_t node=0;node<5;++node) {
            auto& owner=xp.owners[0];const auto& point=kLocalAbNodePositions[node];
            owner.x=point.x;owner.y=point.y;owner.z=point.z;
            assert(xp.game.useArathiBasinNode(owner,node,xp.players)==LocalAbClick::Claimed);
        }
        xp.frames(268); // Capture plus seven 30-point ticks:240, just below first honor260.
        assert(xp.game.arathiBasinObjectives(1)->score(LocalAbTeam::Alliance)==240);
        auto& dead=xp.owners[1];auto& killer=xp.owners[2];
        killer.x=dead.x;killer.y=dead.y;killer.z=dead.z;
        xp.kill(2,1);dead.mana=7;
        xp.frames(4);
        const auto firstXp=localWsgBonusExperience(localWsgBonusHonor(19,1),19);
        assert(dead.dead&&!dead.health&&dead.mana==7&&dead.level==19&&dead.xp==firstXp&&dead.honorPoints==30);
        assert(xp.owners[0].xp==firstXp&&xp.owners[0].honorPoints==30);
        xp.frames(35); // Next award at score540; the corpse is not released on its own in a battleground (4.989/4.1673).
        assert(xp.game.arathiBasinObjectives(1)->score(LocalAbTeam::Alliance)==510);
        const auto oldMana=dead.mana;
        dead.xp=dead.xpToLevel-1;
        xp.frames(1);
        assert(dead.dead&&!dead.health&&dead.level==20&&dead.xp==firstXp-1&&dead.honorPoints==60);
        assert(dead.mana==std::min(oldMana,dead.maxMana));
        const auto before=dead.xp;xp.frames(1);assert(dead.xp==before&&dead.honorPoints==60);
        std::cout<<"PASS actual AB per-call XP, actual PvP death award and dead levelup preserving zero health/resources without duplicate tick\n";
    }
    {
        Fixture rewards(kLocalArathiBasinMap,false,true);
        assert(rewards.game.prepareArathiBasinObjectives(1,rewards.result));
        assert(rewards.game.configureBattlegroundRewards(1,80,rewards.result));
        rewards.game.setAuraOwnerProvider([&]{return std::vector<LocalRealmPlayer*>{
            &rewards.owners[0],&rewards.owners[0],&rewards.owners[1],&rewards.owners[3]};});
        rewards.game.setPvpResurrectionReadyProvider([](uint64_t guid){return guid!=4;});
        for(auto& owner:rewards.owners)owner.honorPoints=0;
        rewards.owners[1].honorPoints=74990;
        for(size_t node=0;node<5;++node) {
            auto& owner=rewards.owners[0];const auto& point=kLocalAbNodePositions[node];
            owner.x=point.x;owner.y=point.y;owner.z=point.z;
            assert(rewards.game.useArathiBasinNode(owner,node,rewards.players)==LocalAbClick::Claimed);
        }
        assert(!rewards.game.configureBattlegroundRewards(1,79,rewards.result));
        rewards.frames(456);
        assert(rewards.game.arathiBasinObjectives(1)->finished());
        assert(rewards.owners[0].honorPoints==992); // Duplicate provider cannot duplicate awards.
        assert(rewards.owners[1].honorPoints==75000);
        assert(rewards.owners[2].honorPoints==124&&rewards.owners[3].honorPoints==0);
        const auto* rows=rewards.game.pvpScores(1);assert(rows);
        for(const auto& row:*rows)assert(row.bonusHonor==(row.guid<=2?992u:row.guid==3?124u:0u));
        rewards.game.setPvpResurrectionReadyProvider([](uint64_t){return true;});
        rewards.frames(12);assert(rewards.owners[3].honorPoints==0); // No retroactive offline award.
        assert(rewards.game.finishBattlegroundObjectives(1,0,rewards.players));
        assert(rewards.owners[0].honorPoints==992&&rewards.owners[1].honorPoints==75000);
        std::cout<<"PASS actual AB honorcap, uncapped scorebonus, GUID-deduplicated provider, offline refusal/no replay and repeated finish\n";
    }
    {
        Fixture missing(kLocalArathiBasinMap,false,true);
        auto content=std::make_shared<LocalWorldContent>(missing.game.content());
        content->objectTemplates.erase(kLocalAbHordeContestedBannerEntry);
        missing.game.useContent(content);
        const auto revision=missing.game.transientObjectsRevision();
        assert(!missing.game.prepareArathiBasinObjectives(1,missing.result));
        assert(!missing.game.arathiBasinObjectives(1)&&missing.game.transientObjects().empty()&&
            missing.game.transientObjectsRevision()==revision);
        std::cout<<"PASS missing future AB banner template rejects setup without publishing objectives or identities\n";
    }
    for(unsigned scenario=0;scenario<7;++scenario) {
        const bool assault=scenario!=0;
        Fixture guides(kLocalArathiBasinMap,false,true);
        assert(!guides.game.prepareBattlegroundSpiritGuides(1,guides.result));
        assert(guides.game.npcs().empty());
        assert(guides.game.prepareArathiBasinObjectives(1,guides.result));
        if(scenario==0) {
            auto sites=guides.game.graveyards();std::erase_if(sites,[](const auto& grave){return grave.id==895;});
            assert(guides.game.setGraveyards(sites,guides.result));
            assert(!guides.game.prepareBattlegroundSpiritGuides(1,guides.result)&&guides.game.npcs().empty());
            assert(guides.game.setGraveyards(buildPinnedLocalGraveyards(),guides.result));
        }
        assert(guides.game.prepareBattlegroundSpiritGuides(1,guides.result));
        assert(guides.game.npcs().size()==2);
        assert(guides.game.prepareBattlegroundSpiritGuides(1,guides.result));
        assert(guides.game.npcs().size()==2);
        auto& capturer=guides.owners[0];
        capturer.x=kLocalAbNodePositions[0].x;capturer.y=kLocalAbNodePositions[0].y;capturer.z=kLocalAbNodePositions[0].z;
        assert(guides.game.useArathiBasinNode(capturer,0,guides.players)==LocalAbClick::Claimed);
        guides.frames(239);assert(guides.game.npcs().size()==2);
        guides.frames(1);assert(guides.game.npcs().size()==3);
        const auto guide=std::find_if(guides.game.npcs().begin(),guides.game.npcs().end(),[](const auto& n){return n.x==kLocalAbSpiritGuidePositions[0].x;});
        assert(guide!=guides.game.npcs().end()&&guide->entry==13116&&guide->bgSpiritChannel&&guide->combatEpoch);
        const auto identity=guide->guid,epoch=guide->combatEpoch;
        const auto guidePosition=kLocalAbSpiritGuidePositions[0];
        auto& player=guides.owners[1];guides.kill(3,1);guides.frames(12);
        // 4.989/4.1673: a battleground is instanceable, so nothing releases the spirit on its own (Player::KillPlayer only sets
        // PLAYER_FIELD_BYTE_RELEASE_TIMER outside instanceable maps); the client's Release Spirit (CMSG_REPOP_REQUEST) does.
        assert(guides.game.execute(player,{LocalAction::Respawn},guides.players,guides.result));
        assert(player.dead&&player.ghost&&player.corpseX==1&&player.corpseY==2&&player.corpseZ==3);
        // Authored ghost movement to the actual guide; corpse stays at kill().
        player.x=guidePosition.x;player.y=guidePosition.y;player.z=guidePosition.z;
        assert(guides.game.queueBattlegroundResurrection(player,identity,guides.result));
        assert(guides.game.battlegroundResurrectionStatus(player,identity)->queued);
        const auto revision=player.positionRevision;
        const auto scores=*guides.game.pvpScores(1);
        if(!assault) {
            guides.frames(108);assert(player.dead);guides.frames(2);assert(player.dead);
            guides.frames(1);assert(!player.dead&&!player.ghost&&player.health==player.maxHealth&&player.instanceId==guides.world);
            assert(player.positionRevision==revision+1);
            assert(*guides.game.pvpScores(1)==scores);
            std::cout<<"PASS actual AB guide factory and node capture spawn, idempotent identity and 30s/strict>500ms resurrection wave\n";
        } else {
            if(scenario==4) {
                auto actors=guides.game.npcs();
                for(auto& actor:actors)if(actor.guid==identity)++actor.combatEpoch;
                guides.game.setRemoteNpcs(actors); // Old queued ticket must not inherit this new epoch.
            }
            auto& enemy=guides.owners[2];enemy.x=kLocalAbNodePositions[0].x;enemy.y=kLocalAbNodePositions[0].y;enemy.z=kLocalAbNodePositions[0].z;
            assert(guides.game.useArathiBasinNode(enemy,0,guides.players)==LocalAbClick::Assaulted);
            assert(!guides.game.battlegroundResurrectionStatus(player,identity));
            assert(!guides.game.queueBattlegroundResurrection(player,identity,guides.result));
            if(scenario==2)++player.positionRevision; // Relocated life-context cannot inherit the saved ticket.
            if(scenario==3)guides.game.setPvpResurrectionReadyProvider([&](uint64_t guid){return guid!=player.guid;});
            if(scenario==5)player.deadTimer=std::numeric_limits<float>::quiet_NaN();
            if(scenario==6) {
                auto actors=guides.game.npcs();
                for(auto& actor:actors)if(actor.guid==identity){actor.npcFlagsOverridden=true;actor.npcFlagsOverride=0;}
                guides.game.setRemoteNpcs(actors); // Permission lost between scheduling and commit.
            }
            const auto afterAssaultRevision=player.positionRevision;
            guides.frames(1);assert(player.x==guidePosition.x&&player.positionRevision==afterAssaultRevision&&guides.game.npcs().size()==3);
            guides.frames(1);assert(guides.game.npcs().size()==2&&player.dead&&player.ghost);
            const auto grave=std::find_if(guides.game.graveyards().begin(),guides.game.graveyards().end(),[](const auto& g){return g.id==898;});
            assert(grave!=guides.game.graveyards().end());
            if(scenario==1)assert(player.positionRevision==revision+1&&player.x==grave->x&&player.y==grave->y&&player.z==grave->z);
            else assert(player.positionRevision==afterAssaultRevision&&player.x==guidePosition.x&&player.y==guidePosition.y&&player.z==guidePosition.z);
            assert(player.corpseX==1&&player.corpseY==2&&player.corpseZ==3&&player.corpseInstanceId==guides.world);
            assert(guides.game.useArathiBasinNode(capturer,0,guides.players)==LocalAbClick::Defended);
            const auto fresh=std::find_if(guides.game.npcs().begin(),guides.game.npcs().end(),[](const auto& n){return n.x==kLocalAbSpiritGuidePositions[0].x;});
            assert(fresh!=guides.game.npcs().end()&&fresh->guid!=identity&&fresh->combatEpoch!=epoch);
            guides.game.setPvpResurrectionReadyProvider({});
            guides.frames(125);assert(player.dead&&player.ghost);
            std::cout<<"PASS actual AB assault scenario="<<scenario<<": revoked queue, 500ms deletion/authorized relocation only, preserved corpse, fresh defense GUID/epoch, no inherited revival\n";
        }
    }
    {
        Fixture death(kLocalArathiBasinMap);
        auto& player=death.owners[1];
        death.kill(2,1);death.frames(13);
        const auto initialRevision=player.positionRevision;
        const auto initialDeath=player;
        const auto assertDeathUnchanged=[&]{
            assert(player.dead==initialDeath.dead&&player.ghost==initialDeath.ghost&&player.health==initialDeath.health&&
                player.mapId==initialDeath.mapId&&player.instanceId==initialDeath.instanceId&&
                player.x==initialDeath.x&&player.y==initialDeath.y&&player.z==initialDeath.z&&
                player.positionRevision==initialRevision&&player.corpseValid==initialDeath.corpseValid&&
                player.corpseMapId==initialDeath.corpseMapId&&player.corpseInstanceId==initialDeath.corpseInstanceId&&
                player.corpseX==initialDeath.corpseX&&player.corpseY==initialDeath.corpseY&&player.corpseZ==initialDeath.corpseZ);
        };
        assert(!death.game.execute(player,{LocalAction::Respawn},death.players,death.result));
        assertDeathUnchanged();
        assert(death.game.prepareArathiBasinObjectives(1,death.result));
        auto sites=death.game.graveyards();
        std::erase_if(sites,[](const auto& site){return site.id==898;});
        assert(death.game.setGraveyards(sites,death.result));
        assert(!death.game.execute(player,{LocalAction::Respawn},death.players,death.result));
        assertDeathUnchanged();
        assert(death.game.setGraveyards(buildPinnedLocalGraveyards(),death.result));
        assert(!death.game.execute(player,{LocalAction::Respawn,99},death.players,death.result));
        assertDeathUnchanged();
        std::cout<<"PASS AB explicit release refusal preserves death/corpse state: missing authority/data and malformed command\n";
    }
    {
        Fixture death(kLocalArathiBasinMap);
        assert(death.game.prepareArathiBasinObjectives(1,death.result));
        auto& capturer=death.owners[0];capturer.x=kLocalAbNodePositions[0].x;capturer.y=kLocalAbNodePositions[0].y;capturer.z=kLocalAbNodePositions[0].z;
        assert(death.game.useArathiBasinNode(capturer,0,death.players)==LocalAbClick::Claimed);
        // Capture while the victim is alive: ticking a dead victim for 60s
        // would already release it at the starting grave before node capture.
        death.frames(240);
        assert(death.game.arathiBasinObjectives(1)->controlled(LocalAbTeam::Alliance)==1);
        auto& player=death.owners[1];
        death.kill(3,1);
        const auto initialRevision=player.positionRevision;
        const auto grave=std::find_if(death.game.graveyards().begin(),death.game.graveyards().end(),
            [](const auto& site){return site.id==895;});
        assert(grave!=death.game.graveyards().end());
        // Keep the actual death position from kill(): no post-death fixture
        // relocation to manufacture the selected grave's catchment.
        const auto corpseX=player.x,corpseY=player.y,corpseZ=player.z;
        death.frames(11);
        assert(player.dead&&!player.ghost&&player.positionRevision==initialRevision);
        assert(!death.game.execute(player,{LocalAction::Respawn},death.players,death.result));
        assert(!player.ghost&&player.x==corpseX&&player.y==corpseY&&player.z==corpseZ);
        death.frames(1); // The three-second boundary: the release is now accepted, but nothing performs it on its own.
        assert(player.dead&&!player.ghost&&player.positionRevision==initialRevision);
        // 4.989/4.1673: in an instanceable map only the client's Release Spirit (CMSG_REPOP_REQUEST) releases the spirit.
        assert(death.game.execute(player,{LocalAction::Respawn},death.players,death.result));
        assert(player.ghost&&player.dead&&!player.health&&player.mapId==529&&player.instanceId==death.world);
        assert(player.x==grave->x&&player.y==grave->y&&player.z==grave->z&&player.orientation==1.25f);
        assert(player.corpseValid&&player.corpseMapId==529&&player.corpseInstanceId==death.world&&
            player.corpseX==corpseX&&player.corpseY==corpseY&&player.corpseZ==corpseZ);
        assert(player.positionRevision==initialRevision+1);
        assert(!death.game.execute(player,{LocalAction::Respawn},death.players,death.result));
        assert(player.positionRevision==initialRevision+1&&player.x==grave->x&&player.y==grave->y&&player.z==grave->z);
        std::cout<<"PASS actual AB ghost release at 3s via Release Spirit: owned nearest pinned grave, corpse/instance/facing preserved, early/repeated release rejected\n";
    }
    Fixture f(kLocalArathiBasinMap,false,true);
    assert(!f.game.arathiBasinObjectives(1));
    assert(f.game.prepareArathiBasinObjectives(1, f.result));
    assert(!f.game.configureBattlegroundRewards(1,0,f.result));
    assert(f.game.configureBattlegroundRewards(1,80,f.result));
    assert(f.game.configureBattlegroundRewards(1,80,f.result));
    assert(!f.game.configureBattlegroundRewards(1,79,f.result));
    LocalFactionReputationBase abAlliance,abHorde;
    abAlliance.factionId=509;abHorde.factionId=510;
    abAlliance.raceMasks[0]=abHorde.raceMasks[0]=0xffffffffu;
    assert(f.game.setFactionReputationBases({abAlliance,abHorde},f.result));
    for(auto& owner:f.owners)owner.honorPoints=0;
    assert(f.game.prepareBattlegroundSpiritGuides(1,f.result));assert(f.game.npcs().size()==2);
    const auto* state = f.game.arathiBasinObjectives(1);
    assert(state && state->active() && !state->finished() && state->match() == 1);
    assert(f.game.prepareArathiBasinObjectives(1, f.result));
    auto banners=f.game.transientObjects();
    assert(banners.size()==LocalArathiBasin::NodeCount);
    assert(banners[0].entry==localAbBannerEntry(0,LocalAbNodePhase::Neutral));

    assert(f.game.useArathiBasinNode(f.owners[0],0,f.players)==LocalAbClick::Invalid); // Wrong location.
    assert(f.game.useArathiBasinNode(f.owners[0],5,f.players)==LocalAbClick::Invalid); // Invalid node.
    LocalRealmPlayer stranger=rewardPlayer(9);stranger.mapId=kLocalArathiBasinMap;stranger.instanceId=f.world;
    stranger.x=kLocalAbNodePositions[0].x;stranger.y=kLocalAbNodePositions[0].y;stranger.z=kLocalAbNodePositions[0].z;
    assert(f.game.useArathiBasinNode(stranger,0,f.players)==LocalAbClick::Invalid); // Not a match member.
    assert(!f.game.execute(stranger,{LocalAction::UseBattlegroundNode,banners[0].guid},f.players,f.result));
    f.owners[0].x=kLocalAbNodePositions[0].x;f.owners[0].y=kLocalAbNodePositions[0].y;f.owners[0].z=kLocalAbNodePositions[0].z;
    const auto untouchedRevision=f.game.transientObjectsRevision();const auto untouchedScores=*f.game.pvpScores(1);
    f.owners[0].z+=100;
    assert(!f.game.execute(f.owners[0],{LocalAction::UseBattlegroundNode,banners[0].guid},f.players,f.result));
    f.owners[0].z=std::numeric_limits<float>::quiet_NaN();
    assert(f.game.useArathiBasinNode(f.owners[0],0,f.players)==LocalAbClick::Invalid);
    f.owners[0].z=kLocalAbNodePositions[0].z;f.owners[0].phaseMask=2;
    assert(!f.game.execute(f.owners[0],{LocalAction::UseBattlegroundNode,banners[0].guid},f.players,f.result));
    assert(f.game.transientObjectsRevision()==untouchedRevision&&*f.game.pvpScores(1)==untouchedScores);
    f.owners[0].phaseMask=1;
    std::cout<<"PASS actual AB banner height/nonfinite/foreign-phase refusal leaves objectives and score counters unchanged\n";
    const auto beforeBannerChange=f.game.transientObjectsRevision();
    assert(f.game.execute(f.owners[0],{LocalAction::UseBattlegroundNode,banners[0].guid},f.players,f.result));
    assert(f.game.transientObjectsRevision()>beforeBannerChange);
    banners=f.game.transientObjects();
    assert(banners[0].entry==kLocalAbAllianceContestedBannerEntry);
    f.owners[2].x=kLocalAbNodePositions[0].x;f.owners[2].y=kLocalAbNodePositions[0].y;f.owners[2].z=kLocalAbNodePositions[0].z;
    assert(f.game.useArathiBasinNode(f.owners[2],0,f.players)==LocalAbClick::ContestSwitched);
    assert(f.game.useArathiBasinNode(f.owners[0],0,f.players)==LocalAbClick::ContestSwitched);
    const auto* counters=f.game.pvpScores(1);assert(counters&&counters->size()==4);
    const auto allianceScore=std::find_if(counters->begin(),counters->end(),[](const auto& row){return row.guid==1;});
    const auto hordeScore=std::find_if(counters->begin(),counters->end(),[](const auto& row){return row.guid==3;});
    assert(allianceScore!=counters->end()&&allianceScore->flagCaptures==2);
    assert(hordeScore!=counters->end()&&hordeScore->flagCaptures==1);
    for (size_t node = 1; node < LocalArathiBasin::NodeCount; ++node) {
        f.owners[0].x=kLocalAbNodePositions[node].x;f.owners[0].y=kLocalAbNodePositions[node].y;f.owners[0].z=kLocalAbNodePositions[node].z;
        assert(f.game.useArathiBasinNode(f.owners[0],node,f.players)==LocalAbClick::Claimed);
    }
    f.frames(239); // 59.75 seconds: host ticking must not capture early.
    assert(f.game.arathiBasinObjectives(1)->controlled(LocalAbTeam::Alliance) == 0);

    assert(f.game.setPvpMatchActive(1, false));
    f.frames(120); // Suspended match: elapsed realm ticks do not advance objectives.
    assert(f.game.arathiBasinObjectives(1)->controlled(LocalAbTeam::Alliance) == 0);
    assert(f.game.setPvpMatchActive(1, true));
    f.frames(1); // Exact 60-second capture and initial five-base score event.
    state = f.game.arathiBasinObjectives(1);
    assert(state && state->controlled(LocalAbTeam::Alliance) == 5);
    assert(f.game.npcs().size()==7); // Five owned node guides plus both starts.
    assert(state->score(LocalAbTeam::Alliance) == LocalArathiBasin::TickPoints[5]);
    counters=f.game.pvpScores(1);assert(counters);
    const auto totalCaptures=std::find_if(counters->begin(),counters->end(),[](const auto& row){return row.guid==1;});
    assert(totalCaptures!=counters->end()&&totalCaptures->flagCaptures==6);
    f.owners[0].x=f.owners[2].x=kLocalAbNodePositions[0].x;
    f.owners[0].y=f.owners[2].y=kLocalAbNodePositions[0].y;
    f.owners[0].z=f.owners[2].z=kLocalAbNodePositions[0].z;
    assert(f.game.useArathiBasinNode(f.owners[2],0,f.players)==LocalAbClick::Assaulted);
    assert(f.game.useArathiBasinNode(f.owners[0],0,f.players)==LocalAbClick::Defended);
    counters=f.game.pvpScores(1);assert(counters);
    const auto allianceCounters=std::find_if(counters->begin(),counters->end(),[](const auto& row){return row.guid==1;});
    const auto hordeCounters=std::find_if(counters->begin(),counters->end(),[](const auto& row){return row.guid==3;});
    assert(allianceCounters!=counters->end()&&allianceCounters->flagCaptures==6&&allianceCounters->flagReturns==1);
    assert(hordeCounters!=counters->end()&&hordeCounters->flagCaptures==2&&hordeCounters->flagReturns==0);
    assert(f.game.arathiBasinObjectives(1)->controlled(LocalAbTeam::Alliance)==5);
    const auto activeBannersRevision=f.game.transientObjectsRevision();
    f.frames(212); // 53 further one-second ticks reach the 1600-resource cap.
    state = f.game.arathiBasinObjectives(1);
    assert(state && state->finished() && !state->active());
    assert(state->winner() == LocalAbTeam::Alliance);
    assert(state->score(LocalAbTeam::Alliance) == kLocalAbMaxTeamScore);
    assert(f.owners[0].honorPoints==992&&f.owners[1].honorPoints==992);
    assert(f.owners[2].honorPoints==124&&f.owners[3].honorPoints==124);
    assert(localReputationStanding(f.owners[0],509)==110);
    assert(localReputationStanding(f.owners[1],509)==110);
    counters=f.game.pvpScores(1);assert(counters);
    for(const auto& row:*counters)assert(row.bonusHonor==(row.guid<=2?992u:124u));
    assert(f.game.finishBattlegroundObjectives(1,0,f.players));
    assert(f.game.finishBattlegroundObjectives(1,0,f.players));
    assert(!f.game.finishBattlegroundObjectives(1,1,f.players));
    assert(f.owners[0].honorPoints==992&&localReputationStanding(f.owners[0],509)==110);
    assert(f.game.transientObjectsRevision()>activeBannersRevision);
    assert(f.game.transientObjects().empty()); // Terminal match removes the clickable views.
    assert(!f.game.setPvpMatchActive(1, true));
    f.frames(2);assert(f.game.npcs().empty()); // Terminal guide retirement completes after500ms.

    std::cout << "PASS AB host lifecycle: active-only tick, pause/resume, capture/scoring/winner and Assaulted/Defended per-player counters\n";
}
