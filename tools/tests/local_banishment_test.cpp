#include "local_group_rewards_fixture.hpp"
#include "game/local_banishment.hpp"
#include "game/local_world_catalog.hpp"
#include <iostream>

using namespace wowee::game;
static void simulate(LocalWorldCatalog& db, uint32_t quest, uint32_t entry, float x,
                     int expected, bool overlap=false, bool expired=false, bool wrongInstance=false) {
    auto content=rewardContent();
    LocalItemDefinition crystal,shard;
    LocalNpcDefinition portal;
    LocalQuestDefinition q;
    std::string err;
    assert(db.item(banishment::Crystal,crystal,err));
    assert(db.item(banishment::Shard,shard,err));
    assert(db.npc(banishment::Portal,portal,err));
    assert(db.quest(quest,q,err) && q.objectives.size()==2);
    assert(q.objectives[0].entry==23327 && q.objectives[0].count==15);
    assert(q.objectives[1].entry==32696);
    content->items={shard,crystal};
    content->quests={q};
    content->npcs[0].id=entry;
    content->npcs.push_back(portal);
    auto owner=rewardPlayer(1), killer=rewardPlayer(2);
    owner.level=killer.level=70;
    owner.quests={{quest,LocalQuestStatus::Active,{0,1}}};
    killer.quests=owner.quests;
    owner.inventory={{32696,1}};
    killer.inventory=owner.inventory;
    LocalGameplay game;
    game.useContent(content);
    std::vector<LocalRealmPlayer*> party{&owner,&killer};
    game.tick(0,party);
    game.setRemoteNpcs({});
    auto use=[&]{return game.execute(owner,{LocalAction::UseItem,0,32696},party,err);};
    assert(!use() && game.npcs().empty());
    owner.inventory.push_back({32569,2});
    owner.quests.front().status=LocalQuestStatus::Complete;
    assert(!use() && game.npcs().empty());
    owner.quests.front().status=LocalQuestStatus::Active;
    if(!use()){std::cerr<<err<<"\n";std::abort();}
    assert(game.npcs().size()==1 && !use());
    assert(owner.inventory[0].itemId==32696 && owner.inventory[0].count==1);
    assert(owner.inventory[1].itemId==32569 && owner.inventory[1].count==1);
    auto summons=game.npcs();
    assert(summons[0].entry==23322 && summons[0].npcSummoner==1 && summons[0].npcSummonTimerMs==180000);
    if(overlap){auto duplicate=summons[0];++duplicate.guid;summons.push_back(duplicate);}
    if(expired)summons[0].npcSummonTimerMs=0;
    if(wrongInstance)++summons[0].instanceId;
    auto enemy=rewardNpc(10,killer.guid);
    enemy.entry=entry;enemy.x=enemy.homeX=x;
    summons.push_back(enemy);
    game.setRemoteNpcs(std::move(summons));
    if(!game.execute(killer,{LocalAction::CastSpell,enemy.guid,1},party,err)){
        std::cerr<<err<<"\n";std::abort();
    }
    assert(game.npcs().back().dead);
    game.tick(.01f,party);
    if(owner.quests.at(0).progress.at(0)!=expected){
        std::cerr<<"entry="<<entry<<" quest="<<quest<<" expected="<<expected<<" got="<<owner.quests[0].progress[0]<<"\n";
        std::abort();
    }
    assert(killer.quests.at(0).progress.at(0)==0);
    if(overlap) {
        for(int kill=2;kill<=15;++kill) {
            auto live=game.npcs();
            live.back()=rewardNpc(10+kill,killer.guid);
            live.back().entry=entry;
            game.setRemoteNpcs(std::move(live));
            killer.globalCooldownMs=0;
            killer.cooldowns.clear();
            assert(game.execute(killer,{LocalAction::CastSpell,uint64_t(10+kill),1},party,err));
            game.tick(.01f,party);
            assert(owner.quests[0].progress[0]==kill);
            assert(owner.quests[0].status==(kill==15?LocalQuestStatus::Complete:LocalQuestStatus::Active));
        }
        assert(killer.quests[0].progress[0]==0);
    }
}
int main(){
    LocalWorldCatalog db;
    std::string err;
    assert(db.load("assets/local_realm/catalog",err));
    for(auto quest : {11026u,11051u}){
        for(auto entry : {19973u,20557u,22195u,22201u,22204u,22291u,22327u,22392u})
            simulate(db,quest,entry,30,1);
        simulate(db,quest,19973,30.01f,0);
        simulate(db,quest,50,0,0);
        simulate(db,quest,19973,0,1,true);
        simulate(db,quest,19973,0,0,false,true);
        simulate(db,quest,19973,0,0,false,false,true);
    }
    std::cout<<"PASS 26 local combat cases for 11026 and 11051, real catalog, owner, cooldown, reagent, instance and range\n";
}
