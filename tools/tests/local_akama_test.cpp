#include "local_group_rewards_fixture.hpp"
#include "game/local_world_catalog.hpp"
#include <iostream>

// The AC script grants event credit at waypoint 12. Exercise the generated
// patrol and linked SmartAI rows with a synthetic spell definition (no DBC).
int main(){
    LocalWorldCatalog db;
    std::string err;
    assert(db.load("assets/local_realm/catalog",err));
    auto c=rewardContent();
    LocalNpcDefinition escort;
    assert(db.npc(22990,escort,err));
    c->npcs={escort};
    c->quests.clear();
    LocalQuestDefinition q;
    assert(db.quest(10985,q,err));
    assert(q.objectives.size()==1 && q.objectives[0].type==LocalQuestObjective::Type::Event);
    c->quests.push_back(q);
    LocalSpellDefinition d;
    d.id=34189; d.clientSpell=d.npcOnly=d.npcUtility=true;
    c->spells.push_back(d);
    LocalGameplay game;
    game.useContent(c);
    auto a=rewardPlayer(1), b=rewardPlayer(2), outside=rewardPlayer(3);
    std::vector<LocalRealmPlayer*> players{&a,&b,&outside};
    for(auto* p:players){
        p->quests={{10985,LocalQuestStatus::Active,{0}}};
        p->level=70;p->mapId=530;p->x=-3644.38f;p->y=316.13f;p->z=35.17f;
    }
    outside.x+=101;
    // A nearby player keeps the summoned escort inside the active world.
    auto witness=rewardPlayer(4);
    witness.mapId=530;
    witness.x=-3569.58f;witness.y=642.18f;witness.z=3.37f;
    players.push_back(&witness);
    game.tick(0,players);
    auto n=rewardNpc();
    n.mapId=530;n.entry=22990;n.hostile=false;n.lootOwner=0;
    n.x=n.homeX=-3569.58f;n.y=n.homeY=642.18f;n.z=n.homeZ=3.37f;
    n.npcSummonType=3;n.npcSummonTimerMs=n.npcSummonLifetimeMs=300000;
    n.health=n.maxHealth=10000;n.level=70;
    game.setRemoteNpcs({n});
    bool sawMovement=false;
    for(int frame=0;frame<1100;++frame){
        game.tick(.25f,players);
        if(!game.npcs().empty()){
            const auto& m=game.npcs()[0];
            witness.x=m.x;witness.y=m.y;witness.z=m.z;
            sawMovement|=m.y<600;
            if(m.y>317.f)assert(!a.quests[0].progress[0]);
        }
        if(a.quests[0].progress[0] && b.quests[0].progress[0])break;
    }
    if(!game.npcs().empty()){
        const auto& m=game.npcs()[0];
        std::cout<<"path="<<m.patrolPathId<<" node="<<m.patrolNode<<" y="<<m.y
                 <<" initialized="<<m.npcSpellTimerInitialized<<std::endl;
    }
    assert(sawMovement);
    assert(a.quests[0].progress[0] && b.quests[0].progress[0] && !outside.quests[0].progress[0]);
    std::cout<<"PASS full patrol, event 10985 for two players, 101 yards excluded\n";
}
