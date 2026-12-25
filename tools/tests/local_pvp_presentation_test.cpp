#include "game/local_pvp_presentation.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace wowee::game;
int main() {
    LocalRealmPlayer self;self.guid=1;self.mapId=489;self.instanceId=9;self.health=100;self.race=1;
    self.x=self.y=self.z=0; // Authored test venue, not the default world spawn.
    auto enemy=self;enemy.guid=2;enemy.x=3; // Same race; only host-assigned match side matters.
    auto ally=self;ally.guid=3;ally.x=1;
    LocalBgOwnerView view;view.owner=1;
    LocalBgQueueView slot;slot.ticket=1;slot.profile=2;slot.map=489;slot.instanceId=9;slot.match=8;slot.phase=4;
    view.slots={slot};view.players={{1,0,true,true},{2,1,true,true},{3,0,true,true},{4,1,true,true}};
    assert(validLocalBgOwnerView(view));
    assert(localPvpViewRelation(self,enemy,view)==LocalPvpRelation::Enemy);
    assert(localPvpViewRelation(self,ally,view)==LocalPvpRelation::Ally);
    assert(localPvpViewPairRelation(self,enemy,self,view)==LocalPvpRelation::Enemy);
    assert(localPvpViewPairRelation(self,ally,enemy,view)==LocalPvpRelation::Enemy);
    auto enemy2=enemy;enemy2.guid=4;
    assert(localPvpViewPairRelation(self,enemy,enemy2,view)==LocalPvpRelation::Ally);
    assert(localPvpViewPairRelation(self,enemy,enemy,view)==LocalPvpRelation::Ally);
    auto bad=view;bad.owner=2;assert(localPvpViewRelation(self,enemy,bad)==LocalPvpRelation::Invalid);
    bad=view;bad.players.push_back(bad.players.back());assert(localPvpViewRelation(self,enemy,bad)==LocalPvpRelation::Invalid);
    bad=view;bad.players[1].entered=false;assert(localPvpViewRelation(self,enemy,bad)==LocalPvpRelation::Invalid);
    auto otherWorld=enemy;otherWorld.instanceId=10;assert(localPvpViewRelation(self,otherWorld,view)==LocalPvpRelation::Invalid);
    auto forged=enemy;forged.guid=99;assert(localPvpViewRelation(self,forged,view)==LocalPvpRelation::Invalid);
    auto returned=self;returned.mapId=0;returned.instanceId=0;
    assert(localPvpViewRelation(returned,enemy,view)==LocalPvpRelation::Unrelated);
    LocalRealmNpc npc;npc.guid=20;npc.health=100;npc.mapId=489;npc.instanceId=9;npc.x=.5f;
    assert(nearestLivingLocalPvpTarget(self,{self,enemy,ally},view,{npc})==2);
    enemy.dead=true;assert(nearestLivingLocalPvpTarget(self,{self,enemy,ally},view,{npc})==20);
    enemy.dead=false;enemy.x=41;assert(nearestLivingLocalPvpTarget(self,{self,enemy,ally},view,{npc})==20);
    enemy.x=std::numeric_limits<float>::quiet_NaN();
    assert(nearestLivingLocalPvpTarget(self,{self,enemy,ally},view,{npc})==20);
    enemy.x=3;auto tied=enemy;tied.guid=4;
    assert(nearestLivingLocalPvpTarget(self,{tied,enemy},view,{})==2);
    assert(!nearestLivingLocalPvpTarget(self,{enemy},view,{},-1));
    std::cout<<"PASS owner-bound host PvP side presentation/real human target selection, unknown/crossworld/duplicate refusal, no race inference; not actual UI producer or hardware acceptance\n";
}
