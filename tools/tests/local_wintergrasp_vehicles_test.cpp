// 4.953 Wintergrasp's workshop vehicles on the host (zone_wintergrasp.cpp of AzerothCore 4e80596): the Demolisher
// Engineer's gossip by rank (the conditions of menu 9923), the Build cast (5 s, broken by movement, at the Control
// Arms within 12 yd), the vehicle in the builder's faction with the builder at the wheel, the war's vehicle
// counters and cap (OnCreatureCreate), the driver without the rank put out (npc_wg_siege_machine) and the counted
// vehicles unsummoned at the war's end (OnBattleEnd).
#include "local_group_rewards_fixture.hpp"
#include "game/local_wintergrasp.hpp"
#include <iostream>
using namespace wowee;
using namespace wowee::game;

namespace {
constexpr uint64_t kEngineerGuid=0xf130000000007599ULL;
LocalGossipCondition aura(uint32_t spell,uint8_t group){LocalGossipCondition c;c.type=1;c.value1=spell;c.elseGroup=group;return c;}
}

int main() {
    std::cout.setf(std::ios::unitbuf);
    auto c=rewardContent();
    for(const auto& b:kLocalWgBuildings) {
        LocalObjectTemplate row;row.entry=b.entry;row.type=33;row.displayId=7000+b.entry%100;row.size=1;row.name="Authored WG building";
        c->objectTemplates[row.entry]=std::move(row);
    }
    {LocalObjectTemplate relic;relic.entry=kLocalWgTitanRelicEntry;relic.type=10;relic.displayId=8000;relic.size=1;relic.name="Authored relic";
     c->objectTemplates[relic.entry]=std::move(relic);}
    // The Gnomish Engineer and gossip_menu_option 9923 with its conditions (option 0: Corporal or Lieutenant,
    // options 1 and 2: Lieutenant).
    LocalNpcDefinition engineer;engineer.id=kLocalWgGnomishEngineer;engineer.name="Gnomish Engineer";engineer.npcFlags=1;engineer.health=100;
    c->npcs.push_back(engineer);
    // 4.954 the guards of both teams and the tower cannon (a vehicle).
    for(const uint32_t entry:{30739u,30740u}) {
        LocalNpcDefinition npc;npc.id=entry;npc.name="Authored WG guard";npc.health=1000;npc.hostile=false;npc.aggroRadius=0;
        npc.respawnSeconds=300;npc.displayId=881;c->npcs.push_back(std::move(npc));
    }
    for(const uint32_t entry:{kLocalWgCatapult,kLocalWgDemolisher,kLocalWgSiegeEngineAlliance,kLocalWgSiegeEngineHorde,kLocalWgTowerCannonEntry}) {
        LocalNpcDefinition npc;npc.id=entry;npc.name="Authored WG vehicle";npc.health=1000;npc.hostile=false;npc.aggroRadius=0;
        npc.respawnSeconds=300;npc.displayId=880;c->npcs.push_back(std::move(npc));
        LocalNpcSpawn spawn;spawn.id=0x3E000000u+entry;spawn.entry=entry;spawn.mapId=0;spawn.x=-90000;spawn.y=-90000;spawn.z=0;
        spawn.vehicleId=entry==kLocalWgDemolisher?106:79;spawn.vehicleSeatCount=entry==kLocalWgCatapult?1:2;spawn.vehicleControllerSeat=0;
        c->spawns.push_back(spawn);
    }
    std::sort(c->npcs.begin(),c->npcs.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    for(const uint32_t id:{kLocalWgSpellCorporal,kLocalWgSpellLieutenant}) {
        LocalSpellDefinition s;s.id=id;s.name=id==kLocalWgSpellCorporal?"Corporal":"Lieutenant";s.itemAreaMarker=true;s.durationMs=3600000;c->spells.push_back(s);
    }
    std::sort(c->spells.begin(),c->spells.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalGossipMenu menu;menu.id=9923;
    const std::array<const char*,3> texts{"I'd like to build a catapult.","I'd like to build a demolisher.","I'd like to build a siege engine."};
    for(uint16_t i=0;i<3;++i) {
        LocalGossipOption o;o.id=i;o.type=1;o.npcFlag=1;o.text=texts[i];
        if(i==0)o.conditions={aura(kLocalWgSpellCorporal,0),aura(kLocalWgSpellLieutenant,1)};
        else o.conditions={aura(kLocalWgSpellLieutenant,0)};
        menu.options.push_back(o);
    }
    c->gossipMenus[menu.id]=menu;c->gossipOwners[kLocalWgGnomishEngineer]={kLocalWgGnomishEngineer,9923,1};
    LocalGameplay game;game.useContent(c);
    LocalRealmNpc gnome=rewardNpc(kEngineerGuid);gnome.entry=kLocalWgGnomishEngineer;gnome.name="Gnomish Engineer";gnome.hostile=false;
    gnome.health=gnome.maxHealth=100;gnome.lootOwner=0;gnome.mapId=kLocalWgMap;gnome.instanceId=0;
    gnome.x=gnome.homeX=5392.91f;gnome.y=gnome.homeY=2975.26f;gnome.z=gnome.homeZ=415.22f;
    game.setRemoteNpcs({gnome});
    // P20 LAN269 level 80: below 75 the war's 5 s task kicks him (PlayersWillBeKick).
    LocalRealmPlayer builder=rewardPlayer(1);builder.race=1;builder.level=80;builder.mapId=kLocalWgMap;builder.instanceId=0;
    const auto stand=[&]{builder.x=5391.f;builder.y=2979.f;builder.z=416.f;};stand();
    game.setPlayerArea(builder.guid,kLocalWgZone,kLocalWgZone);
    std::vector<LocalRealmPlayer*> players{&builder};
    const auto advance=[&](unsigned ms){while(ms){const auto step=std::min(ms,250u);game.tick(step/1000.f,players);ms-=step;}};
    advance(500);
    game.setupWintergrasp(LocalWgTeam::Alliance,1000);
    advance(1500);
    const auto* wg=game.wintergraspState();
    assert(wg&&wg->warTime()&&wg->maxVehicles()[0]==16&&wg->vehicles()[0]==0);
    // P20 LAN269 the war's invitation (SMSG_BATTLEFIELD_MGR_ENTRY_INVITE), accepted (HandleBfEntryInviteResponse).
    {std::string joined;assert(game.execute(builder,{LocalAction::BfEntryInviteResponse,0,1,1},players,joined));stand();}
    const auto alive=[&](uint32_t entry){return std::count_if(game.npcs().begin(),game.npcs().end(),[&](const auto& n){return n.entry==entry&&n.mapId==kLocalWgMap&&!n.dead;});};
    const auto keepGuards=std::count_if(kLocalWgKeepCreatures.begin(),kLocalWgKeepCreatures.end(),[](const auto& k){return k.alliance==30740u;});
    assert(keepGuards>20&&alive(30740)==keepGuards);                                   // the defenders' keep
    assert(alive(30739)==std::ssize(kLocalWgTowerGuards));                                 // the attackers' towers
    assert(alive(kLocalWgTowerCannonEntry)==std::ssize(kLocalWgTurrets)+std::ssize(kLocalWgTowerCannons)); // the war's turrets
    std::cout<<"PASS the keep's guards for the defenders, the towers' for the attackers, the turrets in the war\n";
    std::string why;
    const auto run=[&](LocalAction a,uint64_t target=0,uint32_t id=0,uint32_t bid=0){LocalRealmCommand cmd{a,target,id};cmd.bid=bid;
        const bool ok=game.execute(builder,cmd,players,why);if(!ok)std::cout<<"refused action="<<int(a)<<" "<<why<<"\n";return ok;};
    const auto rank=[&](uint32_t spell){
        std::erase_if(builder.statAuras,[](const auto& a){return a.spellId==kLocalWgSpellCorporal||a.spellId==kLocalWgSpellLieutenant;});
        if(spell){LocalStatAura a;a.spellId=spell;a.remainingMs=3600000;a.mapId=kLocalWgMap;builder.statAuras.push_back(a);}
    };
    // A recruit sees no option; a Corporal the catapult only; a Lieutenant all three.
    assert(run(LocalAction::Interact,kEngineerGuid)&&builder.gossip.menuId==9923&&builder.gossip.options.empty());
    rank(kLocalWgSpellCorporal);
    assert(run(LocalAction::Interact,kEngineerGuid)&&builder.gossip.options.size()==1);
    rank(kLocalWgSpellLieutenant);
    assert(run(LocalAction::Interact,kEngineerGuid)&&builder.gossip.options.size()==3);
    std::cout<<"PASS the engineer's options follow the rank\n";
    // The siege engine (the Alliance's 56661): moving breaks the cast.
    assert(run(LocalAction::GossipSelect,kEngineerGuid,2,9923));
    assert(builder.castingSpellId==kLocalWgBuildSiegeEngineAlliance&&!builder.gossip.open());
    advance(1000);builder.x+=1;advance(250);
    assert(!builder.castingSpellId&&!builder.vehicleGuid&&wg->vehicles()[0]==0);
    stand();
    std::cout<<"PASS movement breaks the Build cast\n";
    // The catapult: five seconds, then the vehicle at the Control Arms with the builder at the wheel.
    assert(run(LocalAction::Interact,kEngineerGuid)&&run(LocalAction::GossipSelect,kEngineerGuid,0,9923));
    assert(builder.castingSpellId==kLocalWgBuildCatapult);
    advance(4500);assert(builder.castingSpellId&&!builder.vehicleGuid);
    advance(750);
    assert(!builder.castingSpellId&&builder.vehicleGuid&&builder.vehicleControl);
    const auto vehicleOf=[&](uint64_t guid)->const LocalRealmNpc*{for(const auto& n:game.npcs())if(n.guid==guid)return &n;return nullptr;};
    const auto* catapult=vehicleOf(builder.vehicleGuid);
    assert(catapult&&catapult->entry==kLocalWgCatapult&&catapult->mapId==kLocalWgMap);
    assert(std::abs(catapult->x-kLocalWgControlArms[0][0])<.01f&&std::abs(catapult->y-kLocalWgControlArms[0][1])<.01f);
    assert(wg->vehicles()[0]==1);
    std::cout<<"PASS the catapult is built at the Control Arms and boarded; the Alliance counts one vehicle\n";
    // A Corporal may drive the catapult; without a rank the driver is put out.
    rank(kLocalWgSpellCorporal);advance(1250);assert(builder.vehicleGuid);
    rank(0);advance(1250);assert(!builder.vehicleGuid);
    std::cout<<"PASS a driver without the rank leaves the vehicle\n";
    // Away from the Control Arms the cast finds no destination.
    rank(kLocalWgSpellLieutenant);stand();
    assert(run(LocalAction::Interact,kEngineerGuid));
    builder.x=5394.f;builder.y=2970.f;builder.z=415.f; // by the engineer, more than 12 yd from the arms
    assert(run(LocalAction::GossipSelect,kEngineerGuid,0,9923)&&!builder.castingSpellId);
    stand();
    // The cap: sixteen vehicles in all for four Alliance workshops.
    for(int i=1;i<16;++i) {
        assert(run(LocalAction::Interact,kEngineerGuid)&&run(LocalAction::GossipSelect,kEngineerGuid,1,9923));
        assert(builder.castingSpellId==kLocalWgBuildDemolisher);
        advance(5250);assert(builder.vehicleGuid);
        assert(run(LocalAction::ExitVehicle));stand();
    }
    assert(wg->vehicles()[0]==16);
    assert(run(LocalAction::Interact,kEngineerGuid)&&run(LocalAction::GossipSelect,kEngineerGuid,1,9923)&&!builder.castingSpellId);
    const auto built=[&]{return std::count_if(game.npcs().begin(),game.npcs().end(),[](const auto& n){return localWgVehicleEntry(n.entry)&&n.mapId==kLocalWgMap&&!n.dead;});};
    assert(built()==16);
    std::cout<<"PASS the counters stop the seventeenth vehicle\n";
    // The war's end unsummons the counted vehicles and clears the counters.
    for(int i=0;i<4*1900&&wg->warTime();++i)game.tick(.25f,players); // the 30 minutes of the war
    assert(!wg->warTime()&&wg->vehicles()[0]==0&&built()==0);
    advance(1250);
    assert(alive(kLocalWgTowerCannonEntry)==0&&alive(30740)==keepGuards); // the turrets hidden again
    std::cout<<"PASS the war's end unsummons the vehicles\n";
    std::cout<<"local_wintergrasp_vehicles_test: ok\n";
    return 0;
}
