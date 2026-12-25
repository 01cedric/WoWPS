#include "game/local_pvp_relations.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    LocalRealmPlayer a,b;a.guid=1;b.guid=2;a.race=b.race=1;
    std::vector<LocalPvpInstance> worlds{{9,7,559,true,{{1,0},{2,1},{3,0}}},
                                       {10,8,559,true,{{4,0},{5,1}}}};
    assert(localPvpRelation(worlds,a,b,false,false)==LocalPvpRelation::Unrelated);
    assert(localPvpRelation(worlds,a,b,true,false)==LocalPvpRelation::Invalid);
    a.mapId=b.mapId=559;a.instanceId=b.instanceId=7;
    assert(localPvpRelation(worlds,a,b,true,true)==LocalPvpRelation::Enemy);
    b.guid=3;
    assert(localPvpRelation(worlds,a,b,true,true)==LocalPvpRelation::Ally);
    b.dead=true;b.health=0;
    assert(localPvpRelation(worlds,a,b,true,true)==LocalPvpRelation::Ally);
    assert(localPvpRelation(worlds,a,a,true,true)==LocalPvpRelation::Ally);
    b.guid=99;assert(localPvpRelation(worlds,a,b,true,true)==LocalPvpRelation::Invalid);
    b.guid=4;b.instanceId=8;assert(localPvpRelation(worlds,a,b,true,true)==LocalPvpRelation::Invalid);
    b.guid=3;b.instanceId=7;b.mapId=0;assert(localPvpRelation(worlds,a,b,true,false)==LocalPvpRelation::Invalid);
    a.instanceId=b.instanceId=65535;a.mapId=b.mapId=559;
    assert(localPvpRelation(worlds,a,b,true,true)==LocalPvpRelation::Invalid);
    a.instanceId=7;b.instanceId=0;b.mapId=0;
    assert(localPvpRelation(worlds,a,b,true,false)==LocalPvpRelation::Invalid);
    a.instanceId=b.instanceId=7;a.mapId=b.mapId=559;b.guid=3;
    worlds[0].members.push_back({3,1});assert(localPvpRelation(worlds,a,b,true,true)==LocalPvpRelation::Invalid);
    std::cout<<"PASS scoped relation authority: assigned teams, dead ally, self, unknown members/maps/worlds and no outside-world race substitution\n";
    // Pure helper proof only. The actual producer fixture supplies integration.
}
