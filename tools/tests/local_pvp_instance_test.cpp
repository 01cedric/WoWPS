#include "game/local_gameplay.hpp"
#include "local_group_rewards_fixture.hpp"
#include <iostream>
using namespace wowee::game;
int main() {
    std::cout.setf(std::ios::unitbuf);
    LocalGameplay game;game.useContent(rewardContent());std::string error;
    assert(game.setClientMaps({{0,0,0,0,"World fixture"},{33,1,5,0,"Dungeon fixture"},
        {489,3,20,0,"Battleground fixture"},{559,4,10,0,"Arena fixture"}},error));
    LocalInstanceState dungeon;dungeon.id=1;dungeon.mapId=33;dungeon.groupId=1;
    assert(game.restoreInstances({dungeon},error));
    uint32_t world=700;
    assert(!game.reservePvpInstance(0,489,false,{{1,0},{2,1}},world,error)&&world==700);
    assert(!game.reservePvpInstance(1,0,false,{{1,0},{2,1}},world,error)&&world==700);
    assert(!game.reservePvpInstance(1,489,true,{{1,0},{2,1}},world,error)&&world==700);
    assert(!game.reservePvpInstance(1,489,false,{{1,0},{1,1}},world,error)&&world==700);
    assert(!game.reservePvpInstance(1,489,false,{{1,2},{2,1}},world,error)&&world==700);
    assert(game.pvpInstances().empty()&&game.instances().size()==1);
    assert(game.reservePvpInstance(1,489,false,{{2,1},{1,0}},world,error)&&world==2);
    uint32_t replay=999;
    assert(game.reservePvpInstance(1,489,false,{{1,0},{2,1}},replay,error)&&replay==world);
    assert(!game.reservePvpInstance(1,559,true,{{1,0},{2,1}},replay,error)&&replay==world);
    assert(!game.reservePvpInstance(2,559,true,{{1,0},{3,1}},replay,error)&&replay==world);
    assert(game.pvpInstances().size()==1&&game.instances().size()==1);
    auto collided=dungeon;collided.id=world;
    assert(!game.restoreInstances({collided},error)&&game.instances().front().id==1);
    auto first=rewardPlayer(1),second=rewardPlayer(2),foreign=rewardPlayer(3);
    LocalPvpLocation start{489,world,1,2,3,0};
    const auto original=foreign;
    assert(!game.transferToPvp(foreign,1,start,error));
    assert(foreign.mapId==original.mapId&&foreign.instanceId==original.instanceId&&foreign.positionRevision==original.positionRevision);
    auto wrong=start;wrong.instanceId=world+1;
    assert(!game.transferToPvp(first,1,wrong,error)&&first.instanceId==0);
    assert(game.transferToPvp(first,1,start,error));assert(game.transferToPvp(second,1,start,error));
    assert(first.mapId==489&&first.instanceId==world&&first.x==1&&first.y==2&&first.z==3);
    // The live validator admits only this world's real reserved members. A
    // newly loaded gameplay without session reservations cannot admit the id.
    first.gameplayInitialized=false;
    assert(game.validatePlayer(first,error));
    auto forged=first;forged.guid=3;assert(!game.validatePlayer(forged,error));
    LocalGameplay fresh;fresh.useContent(rewardContent());assert(!fresh.validatePlayer(first,error));
    assert(!game.releasePvpInstance(1,{&first,&second},error));
    const LocalPvpLocation outside{0,0,11,12,13,0};
    auto unknown=outside;unknown.mapId=9999;
    assert(!game.transferFromPvp(first,1,unknown,error)&&first.instanceId==world);
    assert(!game.transferFromPvp(first,1,start,error)&&first.instanceId==world);
    assert(game.transferFromPvp(first,1,outside,error));
    assert(first.mapId==0&&first.instanceId==0&&first.x==11&&first.y==12&&first.z==13);
    assert(!game.releasePvpInstance(1,{&first,&second},error));
    assert(game.transferFromPvp(second,1,outside,error));
    assert(game.releasePvpInstance(1,{&first,&second},error));
    assert(game.pvpInstances().empty()&&game.instances().size()==1);
    assert(game.restoreInstances({dungeon},error));
    assert(game.reservePvpInstance(2,559,true,{{1,0},{2,1}},replay,error)&&replay>world);
    std::cout<<"PASS real gameplay PvP reservation namespace, replay/membership guards, atomic transfers, occupied release and no durable dungeon pollution\n";
}
