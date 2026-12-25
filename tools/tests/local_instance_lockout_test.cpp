// 3.00: raid lockouts and the instance entry rules - MapDifficulty.dbc reset
// periods and the global reset (InstanceSaveMgr::_ResetOrWarnAll),
// permanent binds (InstanceMap::PermBindAllPlayers), the destination
// (InstanceSaveMgr::PlayerGetDestinationInstanceId), InstanceMap::CannotEnter
// (player cap, encounter in progress, bind mismatch) and
// Player::CheckInstanceCount (AccountInstancesPerHour).
#include "local_party_instances_fixture.hpp"
#include "game/local_instance_content.hpp"
#include <iostream>

namespace {
constexpr uint32_t kBwlPortal=3726,kDeadminesPortal=78,kShadowfangPortal=145,kGraveyardPortal=45,kCathedralPortal=610,
    kArmoryPortal=612,kLibraryPortal=614,kOnyxiaPortal=2848;
constexpr uint32_t kBwl=469,kRazorgore=12435;
constexpr uint32_t kDay=20000; // a local instance day (2024-10-04)

std::vector<LocalInstanceState>::const_iterator find(const LocalGameplay& game,uint32_t id) {
    return std::find_if(game.instances().begin(),game.instances().end(),[&](const auto& i){return i.id==id;});
}
LocalRealmNpc razorgore(const LocalRealmPlayer& near) {
    auto n=rewardNpc(0xf130000000000000ULL|(uint64_t(near.instanceId)<<32)|84388,0);
    n.entry=kRazorgore;n.name="Razorgore the Untamed";n.mapId=kBwl;n.instanceId=near.instanceId;n.spawnId=84388;n.lootOwner=0;
    n.x=n.homeX=near.x+3;n.y=n.homeY=near.y;n.z=n.homeZ=near.z;
    return n;
}
void lockoutContent(LocalGameplay& game,const char* catalog) {
    instanceContent(game,catalog);std::string error;
    assert(game.setAreaTriggers({{kBwlPortal,0,0,0,0,5},{kDeadminesPortal,0,0,0,0,5},{kShadowfangPortal,0,0,0,0,5},{kGraveyardPortal,0,0,0,0,5},
        {kCathedralPortal,0,0,0,0,5},{kArmoryPortal,0,0,0,0,5},{kLibraryPortal,0,0,0,0,5},{kOnyxiaPortal,0,0,0,0,5}},error));
    auto content=std::make_shared<LocalWorldContent>(game.content());
    LocalNpcDefinition boss;boss.id=kRazorgore;boss.name="Razorgore the Untamed";boss.health=10;boss.hostile=true;boss.respawnSeconds=30;
    content->npcs.push_back(boss);std::sort(content->npcs.begin(),content->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    game.useContent(content);
}
// 4.866 MapMgr::PlayerCannotEnter: a raid map only in a raid group (Instance.IgnoreRaid 0); the raids below are entered
// by Group::ConvertToRaid groups.
LocalParty raidGroup(uint32_t id,std::vector<uint64_t> members){LocalParty p;p.id=id;p.members=std::move(members);p.raid=true;return p;}
bool enter(LocalGameplay& game,LocalRealmPlayer& p,uint32_t portal,const std::vector<LocalRealmPlayer*>& players,std::string& result,bool privateMode=false) {
    entrance(p);return game.execute(p,{LocalAction::EnterPortal,privateMode?1ULL:0ULL,portal},players,result);
}
} // namespace

int main(int argc,char** argv) {
    assert(argc==2);std::string result,error;
    // ---- The generated tables.
    {
        const auto* bwl=localInstanceMapRule(kBwl);assert(bwl&&bwl->resetDays==7&&bwl->maxPlayers==40&&bwl->raid);
        const auto* zg=localInstanceMapRule(309);assert(zg&&zg->resetDays==3&&zg->maxPlayers==20&&zg->raid);
        const auto* dm=localInstanceMapRule(36);assert(dm&&!dm->resetDays&&dm->maxPlayers==5&&!dm->raid);
        assert(localInstanceBindCreature(kRazorgore)&&localInstanceBindCreature(10184)&&!localInstanceBindCreature(50));
        // Periods count from day 0: a 7-day period ends on day 20006 (a
        // multiple of 7), a 3-day one on day 20001.
        assert(localInstanceNextResetDay(kDay,7)==20006&&localInstanceNextResetDay(20006,7)==20013&&localInstanceNextResetDay(kDay,3)==20001);
        assert(!localInstanceNextResetDay(kDay,0));
        // P16 BossBoundaryData (CreatureAI::IsInBoundary): Patchwerk (Naxxramas boss 0) inside the 240 yd circle but not in the
        // inverted entrance circle; Gluth (2) also within z 285-310; a boss without rows is unbounded.
        assert(localInstanceInBoundary(533,0,3204.f,-3241.4f,0.f)&&!localInstanceInBoundary(533,0,3130.f,-3210.f,0.f));
        assert(localInstanceInBoundary(533,2,3293.f,-3142.f,300.f)&&!localInstanceInBoundary(533,2,3293.f,-3142.f,320.f));
        assert(!localInstanceInBoundary(533,2,3293.f,-3060.f,300.f)&&localInstanceInBoundary(36,0,0.f,0.f,0.f));
        std::cout<<"PASS tables: Blackwing Lair resets every 7 days for 40 players, Zul'Gurub every 3 days for 20, the Deadmines never (5 players); Razorgore and Onyxia bind\n";
    }
    // ---- Player::CheckInstanceCount: five dungeon instances an hour.
    {
        LocalGameplay game;lockoutContent(game,argv[1]);game.setInstanceClock(kDay,3600);
        auto a=rewardPlayer(1);std::vector<LocalRealmPlayer*> players{&a};
        const uint32_t portals[]={kDeadminesPortal,kShadowfangPortal,kGraveyardPortal,kCathedralPortal};
        std::vector<uint32_t> entered;
        for(const auto portal:portals){assert(enter(game,a,portal,players,result,true));if(std::find(entered.begin(),entered.end(),a.instanceId)==entered.end())entered.push_back(a.instanceId);}
        // The Scarlet Monastery wings are one map (189): one instance.
        assert(entered.size()==3);
        assert(game.execute(a,{LocalAction::LeaveInstance},players,result));
        assert(game.execute(a,{LocalAction::ResetInstances},players,result));  // all three reset, still counted
        assert(game.instances().empty()&&game.instanceEntryTimes().size()==3);
        assert(enter(game,a,kDeadminesPortal,players,result,true));             // 4th
        assert(enter(game,a,kShadowfangPortal,players,result,true));            // 5th
        const auto fifth=a.instanceId;
        entrance(a);assert(!game.execute(a,{LocalAction::EnterPortal,1,kGraveyardPortal},players,result)&&result=="You have entered too many instances recently.");
        assert(a.instanceId==0&&game.instances().size()==2);
        // An instance already counted may be entered again; a raid is not counted against.
        assert(enter(game,a,kShadowfangPortal,players,result,true)&&a.instanceId==fifth);
        assert(!enter(game,a,kBwlPortal,players,result,true)&&result=="You must be in a raid group to enter this instance");
        assert(game.setPartyMembership({raidGroup(1,{1,9})}));
        assert(enter(game,a,kBwlPortal,players,result,true));
        assert(game.setPartyMembership({}));
        // The entries count for an hour of realm time: with one second left
        // (a restored save), a second of ticks frees them.
        {auto rows=game.instanceEntryTimes();assert(rows.size()==6);for(auto& r:rows){assert(r.remainingSeconds==3600);r.remainingSeconds=1;}
         assert(game.restoreInstanceEntryTimes(rows,error));}
        entrance(a);assert(!game.execute(a,{LocalAction::EnterPortal,1,kGraveyardPortal},players,result));
        for(unsigned t=0;t<5;++t)game.tick(.25f,{});
        assert(enter(game,a,kGraveyardPortal,players,result,true));
        assert(game.instanceEntryTimes().size()==1&&game.instanceEntryTimes()[0].instanceId==a.instanceId&&game.instanceEntryTimes()[0].remainingSeconds==3600);
        // Saved rows name a player and an instance id (a reset one still
        // counts, and its id is not handed out again), at most an hour.
        assert(!game.restoreInstanceEntryTimes({{1,a.instanceId,3601}},error));
        assert(!game.restoreInstanceEntryTimes({{0,a.instanceId,10}},error));
        assert(!game.restoreInstanceEntryTimes({{1,0,10}},error));
        assert(game.restoreInstanceEntryTimes({{1,a.instanceId,10},{1,900,20}},error)&&game.instanceEntryTimes()[0].remainingSeconds==10);
        assert(game.setPartyMembership({raidGroup(1,{1,9})}));
        assert(enter(game,a,kOnyxiaPortal,players,result,true)&&a.instanceId>900);
        std::cout<<"PASS AccountInstancesPerHour: a sixth dungeon instance within the hour is refused, one already counted and raids are not; an hour later it opens; saved rows are bounded\n";
    }
    // ---- Permanent binds, the destination rule, CannotEnter, the global reset.
    {
        LocalGameplay game;lockoutContent(game,argv[1]);game.setInstanceClock(kDay,3600);
        auto a=rewardPlayer(1),b=rewardPlayer(2),c=rewardPlayer(3),d=rewardPlayer(4);
        std::vector<LocalRealmPlayer*> all{&a,&b,&c,&d};
        assert(game.setPartyMembership({raidGroup(1,{1,2}),raidGroup(2,{3,4})}));
        assert(enter(game,a,kBwlPortal,all,result)&&enter(game,b,kBwlPortal,all,result)&&a.instanceId==b.instanceId);
        const auto raid=a.instanceId;
        assert(find(game,raid)->resetDay==20006&&find(game,raid)->permanentPlayers.empty());
        // Another party gets its own instance.
        assert(enter(game,c,kBwlPortal,all,result)&&c.instanceId!=raid);
        assert(game.execute(c,{LocalAction::LeaveInstance},all,result));
        // Razorgore's kill binds both players inside (not c elsewhere).
        rewardKill(game,a,all,razorgore(a));
        assert((find(game,raid)->permanentPlayers==std::vector<uint64_t>{1,2}));
        // An encounter in progress keeps others out of a raid.
        {
            auto states=game.instances();for(auto& i:states)if(i.id==raid)i.bossStates={kLocalBossInProgress};
            assert(game.restoreInstances(states,error));
            auto late=rewardPlayer(5);std::vector<LocalRealmPlayer*> scope{&a,&b,&late};
            assert(game.setPartyMembership({raidGroup(1,{1,2,5}),raidGroup(2,{3,4})}));
            assert(!enter(game,late,kBwlPortal,scope,result)&&result=="Unable to zone in while an encounter is in progress.");
            for(auto& i:states)if(i.id==raid)i.bossStates={kLocalBossDone};
            assert(game.restoreInstances(states,error));
            assert(enter(game,late,kBwlPortal,scope,result)&&late.instanceId==raid);
        }
        // The destination: a permanently bound player goes to his own
        // instance even in another party; the other party's is refused
        // while its members are inside (bind mismatch).
        assert(game.setPartyMembership({raidGroup(2,{3,1}),raidGroup(3,{2,4})}));
        assert(game.execute(a,{LocalAction::LeaveInstance},all,result));
        assert(!enter(game,a,kBwlPortal,all,result)&&result=="Transfer Aborted: instance is full"); // b is inside, not in a's party
        assert(game.execute(b,{LocalAction::LeaveInstance},all,result));
        assert(enter(game,a,kBwlPortal,all,result)&&a.instanceId==raid);
        // Player::ResetInstances leaves raids (and bound saves) alone.
        assert(game.execute(a,{LocalAction::LeaveInstance},all,result));
        assert(game.setPartyMembership({}));
        assert(game.execute(a,{LocalAction::ResetInstances},all,result)&&find(game,raid)!=game.instances().end());
        // Saved binds: a player bound to one instance of a map at most.
        {
            auto states=game.instances();auto twice=states;
            for(auto& i:twice)if(i.id!=raid&&i.mapId==kBwl)i.permanentPlayers={1};
            assert(!game.restoreInstances(twice,error));
            auto dup=states;for(auto& i:dup)if(i.id==raid)i.permanentPlayers={1,1};
            assert(!game.restoreInstances(dup,error));
            assert(game.restoreInstances(states,error));
        }
        // The global reset: warnings an hour, 15, 5 and 1 minute ahead to the
        // players inside, then everyone is sent out and the save is gone.
        assert(game.setPartyMembership({raidGroup(1,{1,2})}));
        assert(enter(game,a,kBwlPortal,all,result)&&a.instanceId==raid);
        const auto noticesBefore=game.scriptDialogues().size();
        game.setInstanceClock(20005,86400-3700);game.tick(0.f,all);
        assert(game.scriptDialogues().size()==noticesBefore);
        game.setInstanceClock(20005,86400-3600);game.tick(0.f,all);
        assert(game.scriptDialogues().size()==noticesBefore+1&&game.scriptDialogues().back().text.find("will reset in 1 hour(s).")!=std::string::npos);
        game.setInstanceClock(20005,86400-30);game.tick(0.f,all); // 15, 5 and 1 minute at once
        assert(game.scriptDialogues().size()==noticesBefore+4&&game.scriptDialogues().back().text.find("1 minute(s). Please exit")!=std::string::npos);
        assert(a.instanceId==raid);
        game.setInstanceClock(20006,10);game.tick(0.f,all);
        assert(find(game,raid)==game.instances().end()&&a.instanceId==0&&a.mapId==0&&!a.hasInstanceReturn);
        // c's instance (created the same period) went with it; the binds are gone.
        assert(std::none_of(game.instances().begin(),game.instances().end(),[](const auto& i){return i.mapId==kBwl;}));
        assert(enter(game,a,kBwlPortal,all,result)&&a.instanceId!=raid&&find(game,a.instanceId)->resetDay==20013);
        std::cout<<"PASS raid lockouts: Razorgore's kill saves the players inside, an encounter in progress and a bind mismatch refuse entry, a saved player returns to his own instance, a reset leaves raids alone; the weekly reset warns at 1 h, 15, 5 and 1 min, sends everyone out and removes the saves\n";
    }
    // ---- 3.01 Player::Satisfy: the level range and the quest requirements.
    {
        LocalGameplay game;lockoutContent(game,argv[1]);game.setInstanceIgnoreLevel(false);
        auto low=rewardPlayer(1);low.level=9;std::vector<LocalRealmPlayer*> players{&low};
        assert(!enter(game,low,kDeadminesPortal,players,result)&&result=="You must be at least level 10 to enter."&&game.instances().empty());
        low.level=10;assert(enter(game,low,kDeadminesPortal,players,result));
        // MapDifficulty.dbc's own text where it has one (Utgarde Keep, Pit of Saron).
        assert(game.instanceAccessDenied(low,574,players)=="You must be at least level 65 to enter.");
        // The Pit of Saron: level 78 and "Echoes of Tortured Souls" (24499
        // Alliance, 24511 Horde); the quest's note comes first.
        auto hero=rewardPlayer(2);hero.level=80;hero.race=1;
        const std::string pit="You must complete the quest \"Echoes of Tortured Souls\" before entering the Pit of Saron.";
        assert(game.instanceAccessDenied(hero,658,players)==pit);
        hero.completedQuestIds={24511};assert(game.instanceAccessDenied(hero,658,players)==pit);   // the Horde quest
        hero.completedQuestIds={24499};assert(game.instanceAccessDenied(hero,658,players).empty());
        hero.race=2;assert(game.instanceAccessDenied(hero,658,players)==pit);                    // a Horde character needs 24511
        hero.completedQuestIds={24511};assert(game.instanceAccessDenied(hero,658,players).empty());
        hero.level=77;assert(game.instanceAccessDenied(hero,658,players)==pit);                  // MapDifficulty text
        // Instance.IgnoreLevel skips only the level range.
        game.setInstanceIgnoreLevel(true);assert(game.instanceAccessDenied(hero,658,players).empty());
        low.level=1;assert(game.instanceAccessDenied(low,36,players).empty());
        std::cout<<"PASS access rules: below level 10 the Deadmines refuse, MapDifficulty.dbc's text where it has one, the Pit of Saron wants the faction's quest; Instance.IgnoreLevel skips the level only\n";
    }
    // ---- A save without a reset day is scheduled once the clock is known.
    {
        LocalGameplay game;lockoutContent(game,argv[1]);
        assert(game.restoreInstances({{7,kBwl,1},{8,36,1}},error));
        game.tick(0.f,{});assert(!find(game,7)->resetDay);
        game.setInstanceClock(kDay,0);game.tick(0.f,{});
        assert(find(game,7)->resetDay==20006&&!find(game,8)->resetDay);
        std::cout<<"PASS reset scheduling: a raid save gets its reset day when the clock is first known; a dungeon never\n";
    }
}
