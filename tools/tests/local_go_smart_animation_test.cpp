#include "local_group_rewards_fixture.hpp"
#include "game/local_gameplay.hpp"
#include "game/local_instance_content.hpp"
#include "game/local_melee.hpp"
#include "game/local_npc_spell_profiles.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>

using namespace wowee::game;

// Keep the SQL-profile integration case out of the already-large main test
// function to reduce GCC's peak compiler memory use.
static void runEternalFlameRuntimeTest() __attribute__((noinline));
static void runEternalFlameRuntimeTest() {
    auto content=rewardContent();
    LocalObjectTemplate flameTemplate;flameTemplate.entry=148418;flameTemplate.type=kLocalObjectTypeGoober;
    flameTemplate.displayId=2570;flameTemplate.name="Eternal Flame";content->objectTemplates.emplace(flameTemplate.entry,flameTemplate);
    LocalGameObject flame;flame.id=kLocalInstanceObjectIdBit|47561u;flame.entry=148418;flame.mapId=109;
    flame.displayId=2570;flame.kind=LocalGameObjectKind::Goober;flame.instanceObject=true;flame.playerUsable=true;
    flame.autoCloseMs=86400000;content->gameObjects.push_back(flame);
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=109;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto player=rewardPlayer(109);player.mapId=109;player.instanceId=109;
    std::vector<LocalRealmPlayer*> group{&player};game.tick(0.25f,group);
    const auto initial=game.instanceObjectState(109,flame.id);assert(initial.revision==1);
    std::string result;
    assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(flame.id),flame.id,initial.revision},group,result));
    const auto used=game.instanceObjectState(109,flame.id);
    assert(used.open&&used.activated&&(used.flags&kLocalGoFlagInUse)&&used.remainingMs==86400000);
    for(int i=0;i<20;++i)game.tick(0.25f,group);
    const auto reset=game.instanceObjectState(109,flame.id);
    assert(!reset.activated&&!(reset.flags&kLocalGoFlagInUse)&&reset.remainingMs==0);
    std::cout<<"PASS pinned Eternal Flame profile activates and resets its catalog Goober through SmartGameObjectAI\n";
}

static void runFireAkuMaiGroupRuntimeTest() __attribute__((noinline));
static void runFireAkuMaiGroupRuntimeTest() {
    auto content=rewardContent();
    LocalNpcDefinition snapjaw;snapjaw.id=4825;snapjaw.name="Aku'mai Snapjaw";
    snapjaw.health=snapjaw.damage=100;snapjaw.level=1;snapjaw.hostile=true;content->npcs.push_back(snapjaw);
    LocalObjectTemplate fire;fire.entry=21118;fire.type=1; // pinned GameObject type BUTTON
    fire.displayId=2570;fire.name="Fire of Aku'mai";content->objectTemplates.emplace(fire.entry,fire);
    LocalGameObject object;object.id=kLocalInstanceObjectIdBit|21118u;object.entry=21118;object.mapId=48;
    object.displayId=2570;object.kind=LocalGameObjectKind::Button;object.instanceObject=true;object.playerUsable=true;
    object.x=-862.2f;object.y=-174.25f;object.z=-25.871f;content->gameObjects.push_back(object);
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=48;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto player=rewardPlayer(48);player.mapId=48;player.instanceId=48;player.x=object.x;player.y=object.y;player.z=object.z;
    std::vector<LocalRealmPlayer*> group{&player};game.tick(0.25f,group);
    const auto initial=game.instanceObjectState(48,object.id);std::string result;
    assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(object.id),object.id,initial.revision},group,result));
    const auto& npcs=game.npcs();
    assert(npcs.size()==4);
    assert(std::all_of(npcs.begin(),npcs.end(),[](const auto& n){
        return n.entry==4825&&n.mapId==48&&n.instanceId==48&&n.npcSummoner==0&&n.npcSummonType==6&&n.npcSummonLifetimeMs==300000;
    }));
    std::cout<<"PASS Fire of Aku'mai GO SmartAI executes its pinned four-member, five-minute wild creature group\n";
}

static void runSunkenTempleStatueRuntimeTest() __attribute__((noinline));
static void runSunkenTempleStatueRuntimeTest() {
    assert(localGoSmartOwner(148830u,27898u)==148830);
    assert(std::distance(localGoSmartRows(148830).first,localGoSmartRows(148830).second)==12);
    assert(localNpcSmartConditions(1u,148830,0u).first!=localNpcSmartConditions(1u,148830,0u).second);
    auto content=rewardContent();
    const uint32_t statueGuids[]={27898,27899,28111,28112,28113,28114};
    LocalQuestDefinition idolQuest;idolQuest.id=7;idolQuest.title="Summoned idol quest";
    idolQuest.giverObject=idolQuest.turnInObject=148838;idolQuest.money=7;
    content->quests.push_back(idolQuest);
    const auto objectQuests=content->questsForObject(148838);
    assert(objectQuests.size()==1&&objectQuests.front().id==7);
    assert(content->questsForNpc(148838).empty());
    assert(content->questsForObject(148839).empty());
    assert(content->questsForObject(0).empty());
    assert(content->questsForObject(0x80000000u).empty());
    for(uint32_t entry=148830;entry<=148836;++entry) {
        LocalObjectTemplate t;t.entry=entry;t.type=entry==148836?2u:10u;t.displayId=entry==148836?2615u:212u;
        t.name=entry==148836?"Altar of Hakkar":"Atal'ai Statue";content->objectTemplates[entry]=t;
        const uint32_t guid=entry==148836?11922u:statueGuids[entry-148830u];
        LocalGameObject o;o.id=kLocalInstanceObjectIdBit|guid;o.entry=entry;o.mapId=109;o.displayId=t.displayId;
        o.kind=entry==148836?LocalGameObjectKind::Script:LocalGameObjectKind::Button;o.instanceObject=true;
        o.x=-500.f+float(entry-148830)*5.f;o.y=90.f;o.z=-148.74f;o.playerUsable=entry==148830;content->gameObjects.push_back(o);
    }
    LocalObjectTemplate idol;idol.entry=148838;idol.type=kLocalObjectTypeQuestGiver;idol.displayId=212;idol.size=3;
    idol.data[1]=2833;idol.data[2]=5;idol.name="Idol of Hakkar";
    LocalGossipMenu idolMenu;idolMenu.id=2833;
    LocalGossipOption inscription;inscription.id=4;inscription.type=1;inscription.npcFlag=1;
    inscription.actionMenuId=2834;inscription.text="Read inscription";idolMenu.options.push_back(inscription);
    content->gossipMenus.emplace(2833,idolMenu);
    LocalGossipMenu inscriptionMenu;inscriptionMenu.id=2834;content->gossipMenus.emplace(2834,inscriptionMenu);
    idol.flags=kLocalGoFlagNotSelectable|0x20u; // preserve unrelated template flags
    content->objectTemplates.emplace(idol.entry,idol);
    LocalObjectTemplate light;light.entry=148937;light.type=kLocalObjectTypeGeneric;light.displayId=2473;light.size=10;
    light.name="Atal'ai Light BIG (DND)";content->objectTemplates.emplace(light.entry,light);
    LocalGameObject forcefield;forcefield.id=kLocalInstanceObjectIdBit|149431u;forcefield.entry=149431;
    forcefield.mapId=109;forcefield.kind=LocalGameObjectKind::Door;forcefield.instanceObject=true;
    content->gameObjects.push_back(forcefield);
    // Definition lookup uses lower_bound, as in the loaded production catalog.
    std::sort(content->gameObjects.begin(),content->gameObjects.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=109;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    assert(game.restoreInstances({{109,109,109,0,{},0,{},{},0,{{11,6}}}},error));
    assert(game.instanceData(109,11)==6&&game.instanceObjectState(109,forcefield.id).open);
    auto player=rewardPlayer(109);player.mapId=109;player.instanceId=109;player.x=-500;player.y=90;player.z=-148;
    std::vector<LocalRealmPlayer*> group{&player};game.tick(.25f,group);
    const uint32_t id=kLocalInstanceObjectIdBit|27898u;
    // A rejected durable GO transaction must not run its queued ritual later.
    auto queuedCheckpoint=game.scriptActionCheckpoint();
    const auto priorObjectStates=game.instanceObjectStates();
    const auto priorPlayer=player;std::string rejectedResult;
    const auto priorStatue=game.instanceObjectState(109,id);
    assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(id),id,priorStatue.revision},group,rejectedResult));
    game.restoreScriptActionCheckpoint(std::move(queuedCheckpoint));
    assert(game.restoreInstanceObjectStates(priorObjectStates,error));player=priorPlayer;
    game.tick(0.f,group);
    assert(game.instanceData(109,10)==0&&game.transientObjects().empty());
    for(uint32_t phase=0;phase<6;++phase) {
        const auto* object=content->gameObject(id);assert(object);
        std::string result;
        const auto state=game.instanceObjectState(109,id);
        assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(id),id,state.revision},group,result));
        // The pinned InstanceScript schedules this phase with a zero-delay
        // EventMap event; it must run on Update(0), not wait for a later frame.
        game.tick(0.0f,group);
        const auto statueState=game.instanceObjectState(109,id);
        assert(statueState.flags==(1u<<(phase+16u)));
        const auto lights=game.transientObjects();
        const auto lit=std::find_if(lights.begin(),lights.end(),[&](const auto& o){
            return o.entry==148937u&&o.mapId==109u&&o.instanceId==109u&&
                std::abs(o.x-(-500.f+float(phase)*5.f))<.001f&&std::abs(o.y-90.f)<.001f&&std::abs(o.z+148.74f)<.001f;
        });
        assert(lit!=lights.end()&&std::count_if(lights.begin(),lights.end(),[](const auto& o){return o.entry==148937u;})==phase+1u);
    }
    const auto idols=game.transientObjects();
    // A partial restore must lock only the completed prefix, not the
    // remaining statues: OnGameObjectCreate uses entry < first + phase.
    auto partialInstances=game.instances();
    for(auto& instance:partialInstances)for(auto& value:instance.data)if(value.first==10)value.second=3;
    LocalGameplay partialStatues;partialStatues.useContent(content);
    assert(partialStatues.setClientMaps({map},error));
    assert(partialStatues.restoreInstances(partialInstances,error));
    partialStatues.tick(0.f,group);
    for(uint32_t index=0;index<6;++index)
        assert(partialStatues.instanceObjectState(109,kLocalInstanceObjectIdBit|statueGuids[index]).flags==(index<3?kLocalGoFlagNotSelectable:0u));
    const auto partialObjects=partialStatues.transientObjects();
    assert(std::count_if(partialObjects.begin(),partialObjects.end(),[](const auto& o){return o.entry==148937;})==3);
    assert(std::none_of(partialObjects.begin(),partialObjects.end(),[](const auto& o){return o.entry==148838;}));
    LocalGameplay restoredStatues;restoredStatues.useContent(content);
    assert(restoredStatues.setClientMaps({map},error));
    assert(restoredStatues.restoreInstances(game.instances(),error));
    assert(restoredStatues.instanceData(109,10)==6);
    auto invalidPhase=game.instances();
    for(auto& instance:invalidPhase)for(auto& value:instance.data)if(value.first==10)value.second=7;
    assert(!restoredStatues.restoreInstances(invalidPhase,error));
    assert(restoredStatues.instanceData(109,10)==6); // Failed load preserves the previous state.
    restoredStatues.tick(0.0f,group);
    const auto restoredObjects=restoredStatues.transientObjects();
    assert(std::count_if(restoredObjects.begin(),restoredObjects.end(),[](const auto& o){return o.entry==148937&&o.instanceId==109;})==6);
    assert(std::count_if(restoredObjects.begin(),restoredObjects.end(),[](const auto& o){return o.entry==148838&&o.instanceId==109;})==1);
    for(const auto guid:statueGuids) {
        const auto flags=restoredStatues.instanceObjectState(109,kLocalInstanceObjectIdBit|guid).flags;
        if(flags!=kLocalGoFlagNotSelectable)std::cerr<<"Restored statue guid="<<guid<<" flags="<<flags<<" expected="<<kLocalGoFlagNotSelectable<<'\n';
        assert(flags==kLocalGoFlagNotSelectable);
    }
    std::string restoredResult;
    const auto restoredState=restoredStatues.instanceObjectState(109,id);
    assert(!restoredStatues.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(id),id,restoredState.revision},group,restoredResult));
    assert(restoredStatues.instanceData(109,10)==6);
    restoredStatues.tick(.25f,group);
    assert(restoredStatues.transientObjects().size()==restoredObjects.size());
    const auto idolObject=std::find_if(idols.begin(),idols.end(),[](const auto& o){return o.entry==148838;});
    assert(idolObject!=idols.end()&&idolObject->mapId==109&&idolObject->instanceId==109&&
           std::count_if(idols.begin(),idols.end(),[](const auto& o){return o.entry==148838;})==1);
    assert(game.transientObjectFlags(idolObject->guid)==idol.flags);
    assert(!game.transientObjectFlags(0));
    auto completedInstances=game.instances();
    for(auto& instance:completedInstances)instance.data.insert(instance.data.begin(),{0,kLocalBossDone});
    LocalGameplay completedStatues;completedStatues.useContent(content);
    assert(completedStatues.setClientMaps({map},error));
    assert(completedStatues.restoreInstances(completedInstances,error));
    completedStatues.tick(0.f,group);
    const auto completedObjects=completedStatues.transientObjects();
    const auto completedIdol=std::find_if(completedObjects.begin(),completedObjects.end(),[](const auto& o){return o.entry==148838;});
    assert(completedIdol!=completedObjects.end());
    assert(completedStatues.transientObjectFlags(completedIdol->guid)==0x20u);
    player.x=completedIdol->x;player.y=completedIdol->y;player.z=completedIdol->z;
    std::string questResult;
    assert(!game.execute(player,{LocalAction::Interact,idolObject->guid},group,questResult));
    assert(completedStatues.execute(player,{LocalAction::Interact,completedIdol->guid},group,questResult));
    assert(player.gossip.npcGuid==completedIdol->guid&&player.gossip.menuId==2833&&player.gossip.questMenu);
    assert(player.gossip.options.size()==1&&player.gossip.options.front().id==4);
    assert(!completedStatues.execute(player,{LocalAction::GossipSelect,completedIdol->guid,4,2832},group,questResult));
    assert(completedStatues.execute(player,{LocalAction::GossipSelect,completedIdol->guid,4,2833},group,questResult));
    assert(player.gossip.npcGuid==completedIdol->guid&&player.gossip.menuId==2834);
    assert(completedStatues.execute(player,{LocalAction::Interact,completedIdol->guid},group,questResult));
    assert(!game.execute(player,{LocalAction::AcceptQuest,idolObject->guid,7},group,questResult)); // locked idol
    auto foreignPlayer=player;foreignPlayer.instanceId=110;
    assert(!completedStatues.execute(foreignPlayer,{LocalAction::AcceptQuest,completedIdol->guid,7},{&foreignPlayer},questResult));
    auto distantPlayer=player;distantPlayer.x+=100;
    assert(!completedStatues.execute(distantPlayer,{LocalAction::AcceptQuest,completedIdol->guid,7},{&distantPlayer},questResult));
    assert(completedStatues.execute(player,{LocalAction::AcceptQuest,completedIdol->guid,7},group,questResult));
    const auto priorMoney=player.money;
    assert(completedStatues.execute(player,{LocalAction::TurnInQuest,completedIdol->guid,7},group,questResult));
    assert(player.money==priorMoney+7);
    assert(!completedStatues.execute(player,{LocalAction::TurnInQuest,completedIdol->guid,7},group,questResult));
    assert(player.money==priorMoney+7);
    assert(std::abs(idolObject->x+476.2693f)<.001f&&std::abs(idolObject->y-94.412f)<.001f&&
           std::abs(idolObject->z+189.7297f)<.001f&&std::abs(idolObject->orientation-1.58825f)<.001f);
    std::cout<<"PASS Sunken Temple queued DATA_STATUES phase gates all six synthetic test rows\n";
    std::cout<<"PASS Sunken Temple sixth statue phase summons one map-owned Idol of Hakkar at the verified coordinates\n";
    std::cout<<"PASS Sunken Temple statue phases summon one matching Atal'ai light per step at the pinned statue positions\n";
    std::cout<<"PASS Sunken Temple forcefield initializes active from the saved sixth-defender counter\n";
}

static void runSunkenTempleEranikusFightRuntimeTest() __attribute__((noinline));
static void runSunkenTempleEranikusFightRuntimeTest() {
    assert(localNpcCreatureType(5709u)==2u&&localNpcCreatureType(5718u)==2u);
    assert(localGoSmartOwner(900000u,0u)==900000);
    auto content=rewardContent();
    for(const auto [entry,name]:std::array<std::pair<uint32_t,const char*>,3>{{
        {5709u,"Shade of Eranikus"},{5710u,"Jammal'an"},{5718u,"Dreamscythe"}}}) {
        LocalNpcDefinition npc;npc.id=entry;npc.name=name;npc.health=npc.damage=entry==5710u?1u:100u;npc.level=1;npc.hostile=true;
        content->npcs.push_back(npc);
    }
    content->spawns.push_back({90001u,5709u,109u,1.f,0.f,0.f,0.f});
    content->spawns.push_back({90002u,5710u,109u,2.f,0.f,0.f,0.f});
    content->spawns.push_back({90003u,5718u,109u,3.f,0.f,0.f,0.f});
    LocalGameObject trigger;trigger.id=kLocalInstanceObjectIdBit|900000u;trigger.entry=900000u;
    trigger.mapId=109u;trigger.kind=LocalGameObjectKind::QuestGiver;trigger.instanceObject=true;
    trigger.gossipMenuId=900001u;content->gameObjects.push_back(trigger);
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=109;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto first=rewardPlayer(109u),second=rewardPlayer(110u);
    first.mapId=second.mapId=109u;first.instanceId=109u;second.instanceId=110u;
    std::vector<LocalRealmPlayer*> players{&first,&second};game.tick(.25f,players);
    std::string result;assert(game.execute(first,{LocalAction::Interact,localGameObjectGuid(trigger.id)},players,result));
    const auto find=[&](uint32_t entry,uint32_t instance)->const LocalRealmNpc* {
        const auto it=std::find_if(game.npcs().begin(),game.npcs().end(),[&](const auto& npc){
            return npc.entry==entry&&npc.instanceId==instance;
        });
        return it==game.npcs().end()?nullptr:&*it;
    };
    const auto* dragonkin109=find(5718u,109u);const auto* dragonkin110=find(5718u,110u);
    const auto* shade109=find(5709u,109u);const auto* humanoid109=find(5710u,109u);
    assert(dragonkin109&&dragonkin109->spawnId&&dragonkin109->targetGuid==first.guid);
    assert(dragonkin110&&dragonkin110->spawnId&&!dragonkin110->targetGuid);
    assert(shade109&&shade109->spawnId&&!shade109->targetGuid&&shade109->npcUnitFlagsOverride&&
           (shade109->npcUnitFlags&0x02000000u));
    assert(humanoid109&&humanoid109->spawnId&&!humanoid109->targetGuid);
    assert(game.execute(first,{LocalAction::CastSpell,humanoid109->guid,1u},players,result));
    const auto* shadeAfter109=find(5709u,109u);const auto* shadeAfter110=find(5709u,110u);
    assert(humanoid109->dead&&shadeAfter109&&!(shadeAfter109->npcUnitFlags&0x02000000u));
    assert(shadeAfter110&&(shadeAfter110->npcUnitFlags&0x02000000u));
    std::cout<<"PASS Sunken Temple Jammal'an death makes only his same-instance Shade selectable; Eranikus combat pull remains roster-scoped\n";
}

static void runSunkenTempleGongRuntimeTest() __attribute__((noinline));
static void runSunkenTempleGongRuntimeTest() {
    assert(std::distance(localGoSmartRows(148917).first,localGoSmartRows(148917).second)==7);
    const auto falseCondition=localNpcSmartConditions(1u,148917,1u);
    assert(falseCondition.first!=falseCondition.second&&falseCondition.first->type==kLocalSmartConditionNever);
    // creature_summon_groups 148917 (summonerType 1) group 1 is ten Tomb Fiends 7349. The rows are now generated
    // into localNpcSummonGroup, which SMART_ACTION_SUMMON_CREATURE_GROUP reads first (local_go_smart.inc);
    // the SQL-only GO closure no longer carries them.
    assert(localGoSmartSummonGroup(148917u,1u).first==localGoSmartSummonGroup(148917u,1u).second);
    const auto group=localNpcSummonGroup(148917u,1u);
    assert(std::distance(group.first,group.second)==10);

    auto content=rewardContent();
    for(uint32_t entry:{7349u,7351u,7355u}) {
        LocalNpcDefinition npc;npc.id=entry;npc.name="Atal'ai gong test summon";
        npc.health=npc.damage=100;npc.level=1;content->npcs.push_back(npc);
    }
    LocalObjectTemplate goTemplate;goTemplate.entry=148917;goTemplate.type=kLocalObjectTypeGoober;
    goTemplate.displayId=212;goTemplate.name="Gong";content->objectTemplates.emplace(goTemplate.entry,goTemplate);
    LocalGameObject gong;gong.id=kLocalInstanceObjectIdBit|11923u;gong.entry=148917;gong.mapId=109;
    gong.displayId=212;gong.kind=LocalGameObjectKind::Goober;gong.instanceObject=true;gong.playerUsable=true;
    gong.x=-476.f;gong.y=94.f;gong.z=-190.f;content->gameObjects.push_back(gong);
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=109;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto player=rewardPlayer(109);player.mapId=109;player.instanceId=109;
    player.x=gong.x;player.y=gong.y;player.z=gong.z;
    std::vector<LocalRealmPlayer*> groupPlayers{&player};game.tick(.25f,groupPlayers);
    const auto state=game.instanceObjectState(109,gong.id);std::string result;
    assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(gong.id),gong.id,state.revision},groupPlayers,result));
    const auto& npcs=game.npcs();
    assert(npcs.size()==10);
    assert(std::all_of(npcs.begin(),npcs.end(),[](const auto& npc){return npc.entry==7349&&npc.mapId==109&&npc.instanceId==109;}));
    std::cout<<"PASS pinned Sunken Temple Gong summons only its true GetData(148917)==0 creature group\n";
}

static void runAltarGossipRuntimeTest() __attribute__((noinline));
static void runAltarGossipRuntimeTest() {
    assert(localGoSmartOwner(148836u,11922u)==148836);
    auto content=rewardContent();
    LocalObjectTemplate light;light.entry=148883;light.type=kLocalObjectTypeGeneric;
    light.displayId=2473;light.size=3.5f;light.name="Atal'ai Light SMALL (DND)";
    content->objectTemplates.emplace(light.entry,light);
    LocalGameObject altar;altar.id=kLocalInstanceObjectIdBit|11922u;altar.entry=148836;altar.mapId=109;
    altar.displayId=2615;altar.name="Altar of Hakkar";altar.kind=LocalGameObjectKind::QuestGiver;
    altar.instanceObject=true;altar.playerUsable=true;altar.gossipMenuId=1288;
    altar.x=-420.848f;altar.y=94.749f;altar.z=-174.196f;altar.questEnds={3446};
    content->gameObjects.push_back(altar);
    LocalGossipMenu menu;menu.id=1288;menu.texts.push_back({1923,{}});
    LocalGossipOption option;option.id=0;option.type=1;option.npcFlag=1;option.actionMenuId=1302;
    option.text="How could the altar and the statues be related?";
    option.conditions.push_back({8,0,false,3446,0,0});menu.options.push_back(option);
    content->gossipMenus.emplace(menu.id,menu);
    LocalGossipMenu next;next.id=1302;content->gossipMenus.emplace(next.id,next);
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=109;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto player=rewardPlayer(109);player.mapId=109;player.instanceId=109;
    player.x=altar.x;player.y=altar.y;player.z=altar.z;player.completedQuestIds.push_back(3446);
    std::vector<LocalRealmPlayer*> group{&player};game.tick(0.25f,group);
    const auto guid=localGameObjectGuid(altar.id);std::string result;
    assert(game.execute(player,{LocalAction::Interact,guid},group,result));
    assert(player.gossip.open()&&player.gossip.npcGuid==guid&&player.gossip.menuId==1288);
    assert(player.gossip.textId==1923&&player.gossip.options.size()==1&&player.gossip.options.front().id==0);
    assert(game.nearbyGameObject(player)&&game.nearbyGameObject(player)->id==altar.id);
    assert(game.execute(player,{LocalAction::GossipSelect,guid,0,1288},group,result));
    assert(player.gossip.open()&&player.gossip.npcGuid==guid&&player.gossip.menuId==1302);
    const LocalRealmCommand close{LocalAction::GossipClose,guid,player.gossip.revision,1302};
    auto staleClose=close;--staleClose.id;
    assert(!game.execute(player,staleClose,group,result)&&player.gossip.open());
    auto otherClose=close;otherClose.target=guid+1;
    assert(!game.execute(player,otherClose,group,result)&&player.gossip.open());
    assert(game.execute(player,close,group,result)&&!player.gossip.open());
    assert(!game.execute(player,close,group,result));
    assert(!game.execute(player,{LocalAction::GossipSelect,guid,0,1302},group,result));
    for(int i=0;i<32;++i)game.tick(0.25f,group);
    const auto summoned=game.transientObjects();
    assert(std::any_of(summoned.begin(),summoned.end(),[](const auto& o){return o.entry==148883&&o.instanceId==109;}));
    std::cout<<"PASS Altar of Hakkar opens menu 1288, authoritatively selects option 0 and runs its GO timed list\n";
}

static void runThunderbrewKegSetDataRuntimeTest() __attribute__((noinline));
static void runThunderbrewKegSetDataRuntimeTest() {
    const auto rows=localGoSmartRows(164911);
    assert(std::distance(rows.first,rows.second)==3);
    auto content=rewardContent();
    LocalNpcDefinition npc;npc.id=9537;npc.name="Thunderbrew Keg test creature";
    npc.health=npc.damage=100;npc.level=1;content->npcs.push_back(npc);
    LocalObjectTemplate kegTemplate;kegTemplate.entry=164911;kegTemplate.type=kLocalObjectTypeGoober;
    kegTemplate.displayId=32;kegTemplate.name="Thunderbrew Lager Keg";
    content->objectTemplates.emplace(kegTemplate.entry,kegTemplate);
    for(uint32_t i=0;i<2;++i) {
        LocalGameObject keg;keg.id=kLocalInstanceObjectIdBit|(80000u+i);keg.entry=164911;keg.mapId=48;
        keg.displayId=32;keg.kind=LocalGameObjectKind::Goober;keg.instanceObject=true;keg.playerUsable=true;
        keg.x=float(i)*10.f;keg.y=0;keg.z=0;keg.autoCloseMs=1000;content->gameObjects.push_back(keg);
    }
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=48;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto player=rewardPlayer(48);player.mapId=48;player.instanceId=48;player.x=0;player.y=0;player.z=0;
    LocalRealmNpc target;target.guid=9537;target.entry=9537;target.name="Thunderbrew Keg test creature";
    target.health=target.maxHealth=100;target.mapId=48;target.instanceId=48;target.x=5;target.y=0;target.z=0;
    game.setRemoteNpcs({target});
    std::vector<LocalRealmPlayer*> group{&player};
    game.tick(.25f,group);
    const auto id=kLocalInstanceObjectIdBit|80000u;const auto* object=content->gameObject(id);assert(object);
    const auto state=game.instanceObjectState(48,id);std::string result;
    assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(id),id,state.revision},group,result));
    game.tick(.25f,group);
    const auto& npcs=game.npcs();assert(npcs.size()==1);
    // INC_PHASE belongs to each receiving GO script, never to its selected
    // creature target. The SQL row's remote DATA_SET is exercised here; a
    // synthetic, observable receiver pair is tested separately below.
    assert(npcs[0].smartPhase==0);
    std::cout<<"PASS pinned Thunderbrew keg profiles run both creature-target rows without changing the creature's event phase\n";
}

static void runGoSmartRemoteSetDataRuntimeTest() __attribute__((noinline));
static void runGoSmartRemoteSetDataRuntimeTest() {
    auto content=rewardContent();
    LocalObjectTemplate t;t.entry=164913;t.type=kLocalObjectTypeGoober;t.displayId=32;t.name="Remote SET_DATA test keg";
    content->objectTemplates.emplace(t.entry,t);
    for(uint32_t i=0;i<2;++i) {
        LocalGameObject o;o.id=kLocalInstanceObjectIdBit|(80200u+i);o.entry=164913;o.mapId=48;o.displayId=32;
        o.kind=LocalGameObjectKind::Goober;o.instanceObject=true;o.playerUsable=true;o.autoCloseMs=1000;o.x=float(i)*10.f;
        content->gameObjects.push_back(o);
    }
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=48;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto player=rewardPlayer(48);player.mapId=48;player.instanceId=48;
    std::vector<LocalRealmPlayer*> group{&player};game.tick(.25f,group);
    const auto id=kLocalInstanceObjectIdBit|80200u;const auto* object=content->gameObject(id);assert(object);
    const auto state=game.instanceObjectState(48,id);std::string result;
    assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(id),id,state.revision},group,result));
    game.tick(.25f,group);
    const auto cues=game.takeGameObjectAnimations();
    assert(cues.size()==2);
    assert(cues[0].objectId==(kLocalInstanceObjectIdBit|80200u)&&cues[0].animationId==42);
    assert(cues[1].objectId==(kLocalInstanceObjectIdBit|80201u)&&cues[1].animationId==42);
    std::cout<<"PASS GO SET_DATA reaches every matching nearby instance GO AI and each receiver emits its DATA_SET consequence\n";
}

static void runGoSmartIncPhaseRuntimeTest() __attribute__((noinline));
static void runGoSmartIncPhaseRuntimeTest() {
    auto content=rewardContent();
    LocalObjectTemplate t;t.entry=164912;t.type=1;t.displayId=32;t.name="GO INC_PHASE test button";
    content->objectTemplates.emplace(t.entry,t);
    LocalGameObject o;o.id=kLocalInstanceObjectIdBit|80100u;o.entry=164912;o.mapId=48;o.displayId=32;
    o.kind=LocalGameObjectKind::Button;o.instanceObject=true;o.playerUsable=true;content->gameObjects.push_back(o);
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=48;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto player=rewardPlayer(48);player.mapId=48;player.instanceId=48;
    std::vector<LocalRealmPlayer*> group{&player};game.tick(.25f,group);
    const auto state=game.instanceObjectState(48,o.id);std::string result;
    assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(o.id),o.id,state.revision},group,result));
    game.tick(.25f,group);
    const auto cues=game.takeGameObjectAnimations();
    assert(cues.size()==1&&cues[0].objectId==o.id&&cues[0].animationId==42);
    std::cout<<"PASS GO INC_PHASE advances the script phase before the same GO_STATE_CHANGED dispatch continues\n";
}

static void runGoSmartStoreAndSendTargetListRuntimeTest() __attribute__((noinline));
static void runGoSmartStoreAndSendTargetListRuntimeTest() {
    assert(std::distance(localGoSmartRows(164914).first,localGoSmartRows(164914).second)==3);
    assert(localNpcSmartRows(18696).first!=localNpcSmartRows(18696).second);
    auto content=rewardContent();
    LocalNpcDefinition targetDef;targetDef.id=18696;targetDef.name="GO stored-target receiver";
    targetDef.health=targetDef.damage=100;targetDef.level=1;content->npcs.push_back(targetDef);
    LocalObjectTemplate t;t.entry=164914;t.type=kLocalObjectTypeGoober;t.displayId=32;t.name="GO target-list test";
    content->objectTemplates.emplace(t.entry,t);
    LocalGameObject o;o.id=kLocalInstanceObjectIdBit|80300u;o.entry=164914;o.mapId=48;o.displayId=32;
    o.kind=LocalGameObjectKind::Goober;o.instanceObject=true;o.playerUsable=true;o.autoCloseMs=1000;content->gameObjects.push_back(o);
    LocalGameplay game;game.useContent(content);LocalMapDefinition map;map.id=48;map.instanceType=1;
    std::string error;assert(game.setClientMaps({map},error));
    auto player=rewardPlayer(48);player.mapId=48;player.instanceId=48;
    LocalRealmNpc target;target.guid=18696;target.entry=18696;target.name="GO stored-target receiver";
    target.health=target.maxHealth=100;target.mapId=48;target.instanceId=48;target.x=2;
    game.setRemoteNpcs({target});
    std::vector<LocalRealmPlayer*> group{&player};game.tick(.25f,group);
    const auto state=game.instanceObjectState(48,o.id);std::string result;
    assert(game.execute(player,{LocalAction::UseGameObject,localGameObjectGuid(o.id),o.id,state.revision},group,result));
    game.tick(.25f,group);
    const auto& npcs=game.npcs();
    const auto receiver=std::find_if(npcs.begin(),npcs.end(),[](const auto& n){return n.guid==18696;});
    assert(receiver!=npcs.end());
    const auto stored=std::find_if(receiver->smartStoredTargets.begin(),receiver->smartStoredTargets.end(),
        [](const auto& list){return list.first==1;});
    assert(stored!=receiver->smartStoredTargets.end()&&stored->second==std::vector<uint64_t>{player.guid});
    const auto data=std::find_if(receiver->smartData.begin(),receiver->smartData.end(),
        [](const auto& value){return value.first==1;});
    assert(data!=receiver->smartData.end()&&data->second==1);
    std::cout<<"PASS GO STORE_TARGET_LIST is handed to the selected creature SmartAI before linked SET_DATA\n";
}

int main() {
    std::cout.setf(std::ios::unitbuf);
    runSunkenTempleStatueRuntimeTest();
    runSunkenTempleEranikusFightRuntimeTest();
    runSunkenTempleGongRuntimeTest();
    runThunderbrewKegSetDataRuntimeTest();
    runGoSmartRemoteSetDataRuntimeTest();
    runGoSmartIncPhaseRuntimeTest();
    runGoSmartStoreAndSendTargetListRuntimeTest();
    const auto status=[](const LocalRealmPlayer& p,uint32_t id){
        const auto it=std::find_if(p.quests.begin(),p.quests.end(),[&](const auto& q){return q.id==id;});
        return it==p.quests.end()?LocalQuestStatus::Rewarded:it->status;
    };
    // Pinned owner 142487 (The Sparklematic 5200) has an UPDATE row that
    // targets itself with SEND_GO_CUSTOM_ANIM(0). This is runtime-profile
    // evidence, not an Original-DBC or client-model acceptance claim.
    auto content=rewardContent();
    LocalQuestDefinition eventQuest;eventQuest.id=2;eventQuest.title="GO event";
    eventQuest.objectives={{LocalQuestObjective::Type::Event,0,1}};content->quests.push_back(eventQuest);
    eventQuest.id=3;eventQuest.title="GO party target";content->quests.push_back(eventQuest);
    LocalQuestDefinition killCreditQuest;killCreditQuest.id=4;killCreditQuest.title="GO party kill credit";
    killCreditQuest.objectives={{LocalQuestObjective::Type::Kill,21039,1}};content->quests.push_back(killCreditQuest);
    LocalObjectTemplate summoned; summoned.entry=777;summoned.type=kLocalObjectTypeButton;
    summoned.displayId=123;summoned.name="GO SmartAI test object";content->objectTemplates.emplace(summoned.entry,summoned);
    LocalObjectTemplate smoke=summoned;smoke.entry=778;smoke.name="GO SmartAI smoke";
    content->objectTemplates.emplace(smoke.entry,smoke);
    LocalObjectTemplate keg=summoned;keg.entry=1729;keg.type=kLocalObjectTypeGeneric;keg.displayId=32;keg.name="Tainted Keg";
    content->objectTemplates.emplace(keg.entry,keg);
    LocalObjectTemplate kegSmoke=keg;kegSmoke.entry=1730;kegSmoke.displayId=431;kegSmoke.name="Tainted Keg Smoke";
    content->objectTemplates.emplace(kegSmoke.entry,kegSmoke);
    const auto kegProfile=localGoSmartRows(1729);
    const auto smokeProfile=localGoSmartRows(1730);
    assert(kegProfile.first!=kegProfile.second&&kegProfile.first->event==63&&kegProfile.first->action==67&&
           kegProfile.first+4<kegProfile.second&&(kegProfile.first+4)->action==50&&(kegProfile.first+4)->a1==1730);
    const auto flameProfile=localGoSmartRows(148418);
    assert(flameProfile.first!=flameProfile.second&&flameProfile.first+2<flameProfile.second&&
           flameProfile.first->action==32&&(flameProfile.first+1)->action==118&&
           (flameProfile.first+2)->action==63&&(flameProfile.first+2)->target==19&&
           (flameProfile.first+2)->t1==8440&&localGoSmartOwner(148418,47561)==148418);
    std::cout<<"PASS pinned Eternal Flame SQL profile retains CLOSEST_CREATURE target 19 for entry 8440\n";
    assert(smokeProfile.first!=smokeProfile.second&&smokeProfile.first->event==63&&smokeProfile.first->action==67&&
           smokeProfile.first+5<smokeProfile.second&&(smokeProfile.first+5)->action==51);
    const auto portraitProfile=localGoSmartRows(164819);
    assert(portraitProfile.first!=portraitProfile.second&&portraitProfile.first->event==64&&
           portraitProfile.first->action==88&&portraitProfile.first->a1==16481900&&portraitProfile.first->a2==16481905);
    for(uint32_t i=0;i<6;++i) {
        const auto list=localGoSmartList(16481900+i);
        assert(list.first!=list.second&&list.first->owner==16481900+i&&list.first->event==60&&
               list.first->action==50&&list.first->a1==164820+i);
    }
#ifndef WOWPS_TEST_INCLUDE_GENERATED_GO_PROFILES
    LocalNpcDefinition cleanupTarget;cleanupTarget.id=15892;cleanupTarget.name="GO SmartAI cleanup target";
    cleanupTarget.health=cleanupTarget.damage=100;cleanupTarget.level=1;cleanupTarget.hostile=true;
    content->npcs.push_back(cleanupTarget);
    content->spawns.push_back({42,cleanupTarget.id,90,20.f,25.f,3.f,0.7f});
    LocalGameObject object;object.id=kLocalInstanceObjectIdBit|142487u;object.entry=142487;
    object.mapId=90;object.displayId=1;object.kind=LocalGameObjectKind::QuestGiver;
    object.questEnds={1};
    object.instanceObject=true;content->gameObjects.push_back(object);
    content->quests[0].turnInObject=object.entry;
    std::sort(content->gameObjects.begin(),content->gameObjects.end(),[](const auto& a,const auto& b){return a.id<b.id;});

    LocalGameplay game;game.useContent(content);game.seedGameObjectRandom(9307);
    LocalMapDefinition dungeon;dungeon.id=object.mapId;dungeon.instanceType=1;
    std::string mapError;assert(game.setClientMaps({dungeon},mapError));
    assert(game.setPartyMembership({LocalParty{1,{1,2,3,4}}}));
    auto player=rewardPlayer(1);player.mapId=object.mapId;player.instanceId=7;
    player.x=object.x;player.y=object.y;player.z=object.z;
    player.quests[0].progress[0]=20; // complete the fixture's one kill objective
    player.quests.push_back({2,LocalQuestStatus::Active,{0}});
    player.quests.push_back({3,LocalQuestStatus::Active,{0}});
    player.quests.push_back({4,LocalQuestStatus::Active,{0}});
    auto distant=rewardPlayer(2);distant.mapId=object.mapId;distant.instanceId=7;distant.x=100;
    distant.quests.push_back({2,LocalQuestStatus::Active,{0}});
    distant.quests.push_back({3,LocalQuestStatus::Active,{0}});
    distant.quests.push_back({4,LocalQuestStatus::Active,{0}});
    auto ghost=rewardPlayer(3);ghost.mapId=object.mapId;ghost.instanceId=7;ghost.ghost=true;ghost.x=10;
    ghost.quests.push_back({2,LocalQuestStatus::Active,{0}});
    ghost.quests.push_back({3,LocalQuestStatus::Active,{0}});
    ghost.quests.push_back({4,LocalQuestStatus::Active,{0}});
    auto nearby=rewardPlayer(4);nearby.mapId=object.mapId;nearby.instanceId=7;nearby.x=10;
    nearby.quests.push_back({2,LocalQuestStatus::Active,{0}});
    nearby.quests.push_back({3,LocalQuestStatus::Active,{0}});
    nearby.quests.push_back({4,LocalQuestStatus::Active,{0}});
    std::vector<LocalRealmPlayer*> group{&player,&distant,&ghost,&nearby};
    const auto rows=localGoSmartRows(142487);
    assert(rows.first!=rows.second&&rows.first->event==20&&rows.first->action==26&&rows.first->target==7&&
           rows.first+2<rows.second&&(rows.first+1)->event==20&&(rows.first+1)->action==15&&(rows.first+1)->target==16&&
           rows.first+3<rows.second&&(rows.first+2)->event==20&&(rows.first+2)->action==33&&
           (rows.first+2)->a1==21039&&(rows.first+2)->target==16&&
           (rows.first+3)->event==20&&(rows.first+3)->action==93&&(rows.first+3)->target==1&&
           rows.first+6<rows.second&&(rows.first+4)->event==59&&(rows.first+4)->action==50&&
           (rows.first+4)->a1==1729&&(rows.first+4)->a2==40&&(rows.first+4)->target==8&&
           (rows.first+5)->event==59&&(rows.first+5)->action==50&&(rows.first+5)->a1==778&&
           (rows.first+6)->event==63&&(rows.first+6)->action==67&&(rows.first+6)->a1==1&&
           (rows.first+6)->a2==1000);
    assert(content->instanceObjectsNear(object.mapId,player.x,player.y,120.f).size()==1);
    assert(localGoSmartOwner(object.entry,142487)==142487);
    std::string result;
    assert(game.execute(player,{LocalAction::TurnInQuest,localGameObjectGuid(object.id),1},group,result));
    assert(game.transientObjects().empty()); // CREATE_TIMED_EVENT must defer the summon.
    for(int i=0;i<4;++i)game.tick(0.25f,group);
    auto summonedObjects=game.transientObjects();
    assert(summonedObjects.size()==2&&summonedObjects[0].entry==1729&&summonedObjects[0].mapId==object.mapId&&
           summonedObjects[0].instanceId==player.instanceId&&std::fabs(summonedObjects[0].x-12.f)<0.001f&&
           std::fabs(summonedObjects[0].y-15.f)<0.001f&&std::fabs(summonedObjects[0].z-2.f)<0.001f&&
           std::fabs(summonedObjects[0].orientation-0.5f)<0.001f&&summonedObjects[1].entry==778&&
           std::fabs(summonedObjects[1].x-20.f)<0.001f&&std::fabs(summonedObjects[1].y-25.f)<0.001f);
    for(int i=0;i<3;++i)game.tick(0.25f,group);
    assert(game.npcs().size()==1&&!game.npcs()[0].dead);
    game.tick(0.25f,group);
    assert(game.npcs().size()==1&&game.npcs()[0].spawnId==42&&game.npcs()[0].dead);
    std::cout<<"PASS transient GameObject SmartAI KILL_UNIT resolves its creature GUID and kills that target\n";
    for(int i=0;i<43;++i)game.tick(0.25f,group);
    assert(game.transientObjects().size()==1&&game.transientObjects()[0].entry==1729);
    game.tick(0.25f,group);
    summonedObjects=game.transientObjects();
    assert(summonedObjects.size()==2&&summonedObjects[1].entry==1730&&summonedObjects[1].mapId==object.mapId&&
           summonedObjects[1].instanceId==player.instanceId&&std::fabs(summonedObjects[1].x-0.437117f)<0.001f&&
           std::fabs(summonedObjects[1].y+942.794f)<0.001f&&std::fabs(summonedObjects[1].z-62.93f)<0.001f&&
           std::fabs(summonedObjects[1].orientation+2.54818f)<0.001f);
    for(int i=0;i<100;++i)game.tick(0.25f,group);
    assert(game.transientObjects().size()==1&&game.transientObjects()[0].entry==1729);
    for(int i=0;i<12;++i)game.tick(0.25f,group);
    assert(game.transientObjects().empty());
    std::cout<<"PASS summoned GameObject SmartAI runs JUST_CREATED timer, linked event, nested timed SUMMON_GO, and despawns both objects\n";
    auto events=game.takeGameObjectAnimations();
    assert(!events.empty());
    for(const auto& event:events)
        assert(event.mapId==object.mapId&&event.instanceId==player.instanceId&&
               event.objectId==object.id&&event.animationId==0);
    assert(game.takeGameObjectAnimations().empty());
    assert(status(player,2)==LocalQuestStatus::Complete&&status(distant,2)==LocalQuestStatus::Complete&&
           status(nearby,2)==LocalQuestStatus::Complete&&status(ghost,2)==LocalQuestStatus::Active);
    std::cout<<"PASS GameObject GroupEventHappens credits dungeon party members but not a ghost\n";
    assert(status(player,3)==LocalQuestStatus::Complete&&status(distant,3)==LocalQuestStatus::Complete&&
           status(nearby,3)==LocalQuestStatus::Complete&&status(ghost,3)==LocalQuestStatus::Complete);
    std::cout<<"PASS GameObject AreaExplored INVOKER_PARTY credits same-instance party regardless of range or ghost state\n";
    assert(status(player,4)==LocalQuestStatus::Complete&&status(distant,4)==LocalQuestStatus::Complete&&
           status(nearby,4)==LocalQuestStatus::Complete&&status(ghost,4)==LocalQuestStatus::Complete);
    std::cout<<"PASS GameObject CALL_KILLEDMONSTER INVOKER_PARTY grants the selected same-instance party kill credit\n";
    std::cout<<"PASS pinned instance GameObject SmartAI SEND_GO_CUSTOM_ANIM emits a drained, map/instance/object-scoped cue\n";

    // Open-world quest-giver objects use the catalog quest-object id namespace
    // and the shared (instance 0) SmartGameObjectAI lifecycle.
    object.id=kLocalQuestObjectIdBit|142487u;object.instanceObject=false;object.catalogObject=true;
    content->gameObjects[0]=object;
    LocalGameplay worldGame;worldGame.useContent(content);worldGame.seedGameObjectRandom(9307);
    assert(worldGame.setPartyMembership({LocalParty{2,{5,6,7,8}}}));
    auto worldPlayer=rewardPlayer(5);worldPlayer.mapId=object.mapId;worldPlayer.instanceId=0;
    worldPlayer.x=object.x;worldPlayer.y=object.y;worldPlayer.z=object.z;
    worldPlayer.quests[0].progress[0]=20;
    worldPlayer.quests.push_back({2,LocalQuestStatus::Active,{0}});
    worldPlayer.quests.push_back({3,LocalQuestStatus::Active,{0}});
    worldPlayer.quests.push_back({4,LocalQuestStatus::Active,{0}});
    auto worldDistant=rewardPlayer(6);worldDistant.mapId=object.mapId;worldDistant.x=80;
    worldDistant.quests.push_back({2,LocalQuestStatus::Active,{0}});
    worldDistant.quests.push_back({3,LocalQuestStatus::Active,{0}});
    worldDistant.quests.push_back({4,LocalQuestStatus::Active,{0}});
    auto worldGhost=rewardPlayer(7);worldGhost.mapId=object.mapId;worldGhost.ghost=true;worldGhost.x=10;
    worldGhost.quests.push_back({2,LocalQuestStatus::Active,{0}});
    worldGhost.quests.push_back({3,LocalQuestStatus::Active,{0}});
    worldGhost.quests.push_back({4,LocalQuestStatus::Active,{0}});
    auto worldNearby=rewardPlayer(8);worldNearby.mapId=object.mapId;worldNearby.x=10;
    worldNearby.quests.push_back({2,LocalQuestStatus::Active,{0}});
    worldNearby.quests.push_back({3,LocalQuestStatus::Active,{0}});
    worldNearby.quests.push_back({4,LocalQuestStatus::Active,{0}});
    std::vector<LocalRealmPlayer*> worldGroup{&worldPlayer,&worldDistant,&worldGhost,&worldNearby};
    assert(localGoSmartOwner(object.entry,142487)==142487);
    assert(worldGame.execute(worldPlayer,{LocalAction::TurnInQuest,localGameObjectGuid(object.id),1},worldGroup,result));
    assert(worldGame.transientObjects().empty());
    for(int i=0;i<4;++i)worldGame.tick(0.25f,worldGroup);
    summonedObjects=worldGame.transientObjects();
    assert(summonedObjects.size()==2&&summonedObjects[0].entry==1729&&summonedObjects[0].mapId==object.mapId&&
           summonedObjects[0].instanceId==0&&std::fabs(summonedObjects[0].x-12.f)<0.001f&&
           std::fabs(summonedObjects[0].y-15.f)<0.001f&&std::fabs(summonedObjects[0].z-2.f)<0.001f&&
           std::fabs(summonedObjects[0].orientation-0.5f)<0.001f&&summonedObjects[1].entry==778);
    for(int i=0;i<3;++i)worldGame.tick(0.25f,worldGroup);
    assert(worldGame.npcs().size()==1&&!worldGame.npcs()[0].dead);
    worldGame.tick(0.25f,worldGroup);
    assert(worldGame.npcs().size()==1&&worldGame.npcs()[0].spawnId==42&&worldGame.npcs()[0].dead);
    std::cout<<"PASS open-world transient GameObject SmartAI KILL_UNIT kills its explicit creature target\n";
    for(int i=0;i<43;++i)worldGame.tick(0.25f,worldGroup);
    assert(worldGame.transientObjects().size()==1&&worldGame.transientObjects()[0].entry==1729);
    worldGame.tick(0.25f,worldGroup);
    summonedObjects=worldGame.transientObjects();
    assert(summonedObjects.size()==2&&summonedObjects[1].entry==1730&&summonedObjects[1].mapId==object.mapId&&
           summonedObjects[1].instanceId==0&&std::fabs(summonedObjects[1].x-0.437117f)<0.001f&&
           std::fabs(summonedObjects[1].y+942.794f)<0.001f&&std::fabs(summonedObjects[1].z-62.93f)<0.001f&&
           std::fabs(summonedObjects[1].orientation+2.54818f)<0.001f);
    for(int i=0;i<100;++i)worldGame.tick(0.25f,worldGroup);
    assert(worldGame.transientObjects().size()==1&&worldGame.transientObjects()[0].entry==1729);
    for(int i=0;i<12;++i)worldGame.tick(0.25f,worldGroup);
    assert(worldGame.transientObjects().empty());
    std::cout<<"PASS open-world summoned GameObject SmartAI runs its timed nested event and despawns both objects\n";
    events=worldGame.takeGameObjectAnimations();
    assert(!events.empty());
    for(const auto& event:events)
        assert(event.mapId==object.mapId&&event.instanceId==0&&event.objectId==object.id&&event.animationId==0);
    assert(worldGame.takeGameObjectAnimations().empty());
    assert(status(worldPlayer,2)==LocalQuestStatus::Complete&&status(worldNearby,2)==LocalQuestStatus::Complete&&
           status(worldDistant,2)==LocalQuestStatus::Active&&status(worldGhost,2)==LocalQuestStatus::Active);
    std::cout<<"PASS GameObject GroupEventHappens uses open-world reward distance and released-corpse filtering\n";
    assert(status(worldPlayer,3)==LocalQuestStatus::Complete&&status(worldNearby,3)==LocalQuestStatus::Complete&&
           status(worldDistant,3)==LocalQuestStatus::Complete&&status(worldGhost,3)==LocalQuestStatus::Complete);
    std::cout<<"PASS GameObject AreaExplored INVOKER_PARTY credits same-world-map party regardless of range or ghost state\n";
    assert(status(worldPlayer,4)==LocalQuestStatus::Complete&&status(worldDistant,4)==LocalQuestStatus::Complete&&
           status(worldNearby,4)==LocalQuestStatus::Complete&&status(worldGhost,4)==LocalQuestStatus::Complete);
    std::cout<<"PASS GameObject CALL_KILLEDMONSTER INVOKER_PARTY grants the selected same-world-map party kill credit\n";
    std::cout<<"PASS pinned world quest-giver SmartAI animation cue remains scoped to the open-world object\n";

    // A separate in-instance owner exercises the runtime side of the
    // generator's GO-owned timed-list summon closure. Install its full content
    // before building the spatial catalog with useContent().
    auto listContent=rewardContent();
    for(uint32_t entry=1741;entry<=1743;++entry) {
        LocalObjectTemplate listOwnerTemplate=summoned;listOwnerTemplate.entry=entry;
        listOwnerTemplate.name="GO timed-list owner";listContent->objectTemplates.emplace(entry,listOwnerTemplate);
    }
    listContent->objectTemplates.emplace(1730,kegSmoke);
    for(uint32_t entry=1741;entry<=1743;++entry) {
        LocalGameObject listOwner;listOwner.id=kLocalInstanceObjectIdBit|entry;listOwner.entry=entry;
        listOwner.mapId=object.mapId;listOwner.displayId=123;listOwner.kind=LocalGameObjectKind::Script;
        listOwner.instanceObject=true;listContent->gameObjects.push_back(listOwner);
    }
    LocalGameObject resetGoober;resetGoober.id=kLocalInstanceObjectIdBit|1744u;resetGoober.entry=1744;
    resetGoober.mapId=object.mapId;resetGoober.displayId=123;resetGoober.kind=LocalGameObjectKind::Goober;
    resetGoober.instanceObject=true;resetGoober.playerUsable=true;resetGoober.autoCloseMs=5000;
    resetGoober.x=object.x+1.f;listContent->gameObjects.push_back(resetGoober);
    std::sort(listContent->gameObjects.begin(),listContent->gameObjects.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    LocalGameplay listGame;listGame.useContent(listContent);
    assert(listGame.setClientMaps({dungeon},mapError));
    assert(listGame.setPartyMembership({LocalParty{99,{99,100}}}));
    auto listPlayer=rewardPlayer(99);listPlayer.mapId=object.mapId;listPlayer.instanceId=7;
    auto listPartyMember=rewardPlayer(100);listPartyMember.mapId=object.mapId;listPartyMember.instanceId=7;
    std::vector<LocalRealmPlayer*> listGroup{&listPlayer,&listPartyMember};
    listGame.tick(0.25f,listGroup); // load the GO SmartAI before its player-use transition
    auto gooberState=listGame.instanceObjectState(7,resetGoober.id);std::string gooberResult;
    assert(listGame.execute(listPlayer,{LocalAction::UseGameObject,localGameObjectGuid(resetGoober.id),resetGoober.id,
                                        gooberState.revision},listGroup,gooberResult));
    gooberState=listGame.instanceObjectState(7,resetGoober.id);
    assert(gooberState.activated&&gooberState.open&&(gooberState.flags&kLocalGoFlagInUse)&&gooberState.remainingMs==5000);
    assert(localGoSmartRows(1744).first!=localGoSmartRows(1744).second&&localGoSmartRows(1744).first->event==70&&
           localGoSmartRows(1744).first->action==32);
    listGame.tick(0.25f,listGroup); // GO_ACTIVATED is delivered to GO_STATE_CHANGED and resets the in-use goober
    gooberState=listGame.instanceObjectState(7,resetGoober.id);
    assert(!gooberState.activated&&!gooberState.open&&!(gooberState.flags&kLocalGoFlagInUse)&&gooberState.remainingMs==0);
    std::cout<<"PASS instance GO SMART_ACTION_RESET_GOBJECT releases an in-use goober\n";
    for(int i=0;i<6;++i)listGame.tick(0.25f,listGroup);
    summonedObjects=listGame.transientObjects();
    assert(std::count_if(summonedObjects.begin(),summonedObjects.end(),[](const auto& go){return go.entry==1730&&go.instanceId==7;})==3);
    std::cout<<"PASS instance GO JUST_CREATED runs timed, random timed, and range timed lists that each summon a GameObject\n";
#endif
#ifdef WOWPS_TEST_INCLUDE_GENERATED_GO_PROFILES
    runEternalFlameRuntimeTest();
    runFireAkuMaiGroupRuntimeTest();
    runAltarGossipRuntimeTest();
#endif
}
