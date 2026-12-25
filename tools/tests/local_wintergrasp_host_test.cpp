// 4.952/4.955 Wintergrasp on the host (BattlefieldWG of AzerothCore 4e80596): the war's clock, the characters of the
// zone joining the war (OnPlayerJoinWar's teleport, Recruit), the buildings and the Titan Relic as objects, the
// vehicles' building damage, the relic's click ending the war, the zone's world states and the graveyards.
#include "local_group_rewards_fixture.hpp"
#include "game/local_wintergrasp.hpp"
#include <iostream>
using namespace wowee;
using namespace wowee::game;

int main() {
    std::cout.setf(std::ios::unitbuf);
    auto c=rewardContent();
    for(const auto& b:kLocalWgBuildings) {
        LocalObjectTemplate row;row.entry=b.entry;row.type=33;row.displayId=7000+b.entry%100;row.size=1;row.name="Authored WG building";
        c->objectTemplates[row.entry]=std::move(row);
    }
    {LocalObjectTemplate relic;relic.entry=kLocalWgTitanRelicEntry;relic.type=10;relic.displayId=8000;relic.size=1;relic.name="Authored relic";
     c->objectTemplates[relic.entry]=std::move(relic);}
    // 4.955 the portals and vehicle teleporters; a keep guard of the Horde.
    for(const uint32_t entry:{kLocalWgDefenderPortalEntry,kLocalWgVehicleTeleporterEntry}) {
        LocalObjectTemplate row;row.entry=entry;row.type=entry==kLocalWgDefenderPortalEntry?22:5;row.displayId=8244;row.size=1;row.name="Authored WG portal";
        c->objectTemplates[row.entry]=std::move(row);
    }
    {LocalNpcDefinition guard;guard.id=30739;guard.name="Authored WG guard";guard.health=1;guard.hostile=true;guard.aggroRadius=0;
     guard.respawnSeconds=300;guard.displayId=881;c->npcs.push_back(guard);
     std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});}
    LocalGameplay game;game.useContent(c);game.setRemoteNpcs({});
    LocalRealmPlayer alliance=rewardPlayer(1),horde=rewardPlayer(2),low=rewardPlayer(3);
    alliance.race=1;horde.race=2;low.race=1;alliance.level=horde.level=80;low.level=70;
    for(auto* p:{&alliance,&horde,&low}){p->mapId=kLocalWgMap;p->instanceId=0;p->x=4600;p->y=2800;p->z=400;game.setPlayerArea(p->guid,kLocalWgZone,kLocalWgZone);}
    std::vector<LocalRealmPlayer*> players{&alliance,&horde,&low};
    const auto advance=[&](unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,players);ms-=step;}};
    advance(500);
    assert(game.wintergraspState()&&!game.wintergraspState()->warTime());
    game.setupWintergrasp(LocalWgTeam::Horde,3000);
    const auto* wg=game.wintergraspState();
    assert(wg&&wg->defender()==LocalWgTeam::Horde);
    const auto views=[&]{return game.transientObjects();};
    const auto count=[&](uint32_t entry){const auto v=views();return std::count_if(v.begin(),v.end(),[&](const auto& o){return o.entry==entry&&o.mapId==kLocalWgMap;});};
    for(const auto& b:kLocalWgBuildings)assert(count(b.entry)==1);
    assert(count(kLocalWgTitanRelicEntry)==0);
    std::cout<<"PASS the buildings stand between wars\n";
    // P20 LAN269 the Battlefield Manager: 15 minutes ahead (here at once: the clock starts below the grouping time) the zone's
    // characters are asked to the queue (SMSG_BATTLEFIELD_MGR_QUEUE_INVITE); one accepts (QUEUE_REQUEST_RESPONSE).
    const auto noticesOf=[&](uint64_t guid,uint8_t kind){const auto all=game.unitNotices();
        return std::count_if(all.begin(),all.end(),[&](const LocalUnitNotice& n){return n.recipient==guid&&n.kind==kind;});};
    advance(1000);assert(!wg->warTime()&&wg->grouping());
    assert(noticesOf(1,kLocalNoticeBfQueueInvite)==1&&noticesOf(2,kLocalNoticeBfQueueInvite)==1);
    {std::string queued;assert(game.execute(alliance,{LocalAction::BfQueueInviteResponse,0,1,1},players,queued)&&noticesOf(1,kLocalNoticeBfQueueResponse)==1);
     assert(!game.execute(alliance,{LocalAction::BfQueueInviteResponse,0,2,1},players,queued));} // not Wintergrasp's battle id
    advance(2500);
    assert(wg->warTime()&&count(kLocalWgTitanRelicEntry)==1);
    // The war's invitation (SMSG_BATTLEFIELD_MGR_ENTRY_INVITE) to the characters of level 75+; nobody joins before the answer.
    assert(noticesOf(1,kLocalNoticeBfEntryInvite)==1&&noticesOf(2,kLocalNoticeBfEntryInvite)==1&&noticesOf(3,kLocalNoticeBfEntryInvite)==0);
    assert(!wg->playerState(1)&&!wg->playerState(2));
    {std::string joined;
     assert(game.execute(alliance,{LocalAction::BfEntryInviteResponse,0,1,1},players,joined)&&noticesOf(1,kLocalNoticeBfEntered)==1);
     assert(game.execute(horde,{LocalAction::BfEntryInviteResponse,0,1,1},players,joined));
     assert(!game.execute(horde,{LocalAction::BfEntryInviteResponse,0,1,1},players,joined));} // answered already
    // The level 70 character is kicked to KickPosition after 10 s (PlayersWillBeKick).
    advance(15000);assert(std::abs(low.x-5728.117f)<1&&std::abs(low.y-2714.346f)<1);
    // Joining: the level 80 characters, the defenders into the keep, the attackers to their camp.
    assert(wg->playerState(1)&&wg->playerState(2)&&!wg->playerState(3));
    assert(std::abs(horde.x-kLocalWgDefenderEntrance.x)<1&&std::abs(alliance.x-kLocalWgAttackerEntrances[0].x)<1);
    assert(wg->playerState(1)->rank==LocalWgRank::Recruit);
    const auto state=[&](uint64_t guid,uint32_t key)->int64_t{for(auto [k,v]:game.outdoorWorldStates(guid))if(k==key)return v;return -1;};
    assert(state(1,kLocalWgWsActive)==0&&state(1,kLocalWgWsShow)==1&&state(1,kLocalWgWsDefender)==1&&state(1,kLocalWgWsControl)==1);
    std::cout<<"PASS the war starts: the characters of level 75+ join, teleported; the zone's world states\n";
    // 4.955 the portals and vehicle teleporters stand; a portal's click does nothing (54640 acts in SotA only).
    assert(count(kLocalWgDefenderPortalEntry)==10&&count(kLocalWgVehicleTeleporterEntry)==2);
    {LocalTransientObjectView portal{};for(const auto& o:views())if(o.entry==kLocalWgDefenderPortalEntry)portal=o;
     std::string said;assert(game.execute(horde,{LocalAction::Interact,portal.guid},players,said)&&said=="Nothing happens");}
    // HandleKill of a keep creature: the attacker's Recruit stack grows.
    {const LocalRealmNpc* guard=nullptr;for(const auto& n:game.npcs())if(n.entry==30739&&n.mapId==kLocalWgMap&&!n.dead){guard=&n;break;}
     assert(guard);const auto guardGuid=guard->guid;
     const auto before=wg->playerState(1)->stacks;
     alliance.x=guard->x+1;alliance.y=guard->y;alliance.z=guard->z;
     std::string hit;const bool attacked=game.execute(alliance,{LocalAction::Attack,guardGuid},players,hit);if(!attacked)std::cout<<"attack refused: "<<hit<<"\n";assert(attacked);
     for(int i=0;i<40;++i){game.tick(.25f,players);bool alive=false;for(const auto& n:game.npcs())if(n.guid==guardGuid&&!n.dead)alive=true;if(!alive)break;}
     bool dead=true;for(const auto& n:game.npcs())if(n.guid==guardGuid&&!n.dead)dead=false;
     assert(dead&&wg->playerState(1)->stacks==before+1);}
    std::cout<<"PASS the defenders' portals and vehicle teleporters; a keep guard's death counts for the rank\n";
    // The relic stays closed; the demolisher's Boulder breaks the last door (30000 at 1000 each).
    LocalTransientObjectView relic{};for(const auto& o:views())if(o.entry==kLocalWgTitanRelicEntry)relic=o;
    assert(relic.flags==kLocalGoFlagNotSelectable);
    alliance.x=kLocalWgTitanRelic.x;alliance.y=kLocalWgTitanRelic.y;alliance.z=kLocalWgTitanRelic.z;
    std::string message;
    assert(!game.execute(alliance,{LocalAction::Interact,relic.guid},players,message));
    const auto& door=kLocalWgBuildings.back();
    assert(door.type==LocalWgBuildingType::DoorLast);
    assert(!game.damageWintergraspBuildings(horde,50999,door.at.x,door.at.y,door.at.z,players)); // its own keep
    for(int i=0;i<30;++i)assert(game.damageWintergraspBuildings(alliance,50999,door.at.x,door.at.y,door.at.z,players));
    assert(wg->buildings().back().destroyed&&wg->relicInteractable());
    for(const auto& o:views())if(o.entry==kLocalWgTitanRelicEntry)assert(!o.flags);
    for(const auto& o:views())if(o.entry==door.entry)assert(o.flags==0x400u); // GO_FLAG_DESTROYED
    std::cout<<"PASS the vehicles' building damage breaks the last door and opens the relic\n";
    // The attackers' click on the relic: the keep changes hands, the buildings rise again.
    assert(game.execute(alliance,{LocalAction::Interact,relic.guid},players,message));
    assert(!wg->warTime()&&wg->defender()==LocalWgTeam::Alliance&&count(kLocalWgTitanRelicEntry)==0);
    for(const auto& o:views())if(o.entry==door.entry)assert(!o.flags);
    assert(state(1,kLocalWgWsControl)==2&&state(1,kLocalWgWsAllianceKeepCaptured)==1);
    assert(!wg->playerState(1));
    std::cout<<"PASS the relic takes the keep for the attackers\n";
    // Leaving the zone drops the world states.
    game.setPlayerArea(3,12,9);advance(1000);
    assert(game.outdoorWorldStates(3).empty());
    std::cout<<"local_wintergrasp_host_test: ok\n";
    return 0;
}
