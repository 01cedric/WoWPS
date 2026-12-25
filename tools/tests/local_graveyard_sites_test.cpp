#include "game/local_graveyard_sites.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <set>
using namespace wowee::game;
int main(){
 const auto sites=buildPinnedLocalGraveyards();assert(sites.size()==723);assert(kLocalGraveyardPositions.size()==601); // 4.903 + BattlegroundEY's six, 4.909 + AV_GRAVE_FROSTWOLF, 4.942 + BattlegroundSA's five, 4.949 + BattlegroundIC's seven
 std::set<std::pair<uint32_t,uint32_t>> keys;unsigned neutral=0,alliance=0,horde=0;
 for(size_t i=0;i<kLocalGraveyardLinks.size();++i){
  const auto&s=sites[i];const auto&l=kLocalGraveyardLinks[i];assert(s.id==l.id&&s.zoneId==l.zoneId);
  assert(keys.emplace(s.id,s.zoneId).second);assert(std::isfinite(s.x)&&std::isfinite(s.y)&&std::isfinite(s.z));
  assert(std::abs(s.x)<=100000&&std::abs(s.y)<=100000&&std::abs(s.z)<=100000);assert(s.orientation==0);
  auto p=std::find_if(kLocalGraveyardPositions.begin(),kLocalGraveyardPositions.end(),[&](auto&p){return p.id==s.id;});
  assert(p!=kLocalGraveyardPositions.end());assert(s.mapId==p->mapId&&s.x==p->x&&s.y==p->y&&s.z==p->z);
  if(l.team==0){assert(s.raceMask==0);neutral++;}
  if(l.team==469){assert(s.raceMask==1101);alliance++;}
  if(l.team==67){assert(s.raceMask==690);horde++;}
 }
 assert(neutral==573&&alliance==66&&horde==65);
 auto find=[&](unsigned id,unsigned zone)->const LocalGraveyardSite&{auto i=std::find_if(sites.begin(),sites.end(),[&](auto&s){return s.id==id&&s.zoneId==zone;});assert(i!=sites.end());return *i;};
 // Same physical site intentionally changes eligibility by death zone.
 const auto&a=find(32,14);const auto&b=find(32,1637);assert(a.raceMask==0&&b.raceMask==1101);assert(a.mapId==1&&a.x==b.x&&a.y==b.y&&a.z==b.z);
 const auto&r=find(2,44);assert(r.mapId==0&&r.x==-9194.31f&&r.y==-2313.26f&&r.z==88.8265f);
 // 4.903 the Eye of the Storm script graveyards follow the zone joins, neutral in zone 3820.
 for(unsigned id=1103;id<=1108;++id){const auto&e=find(id,3820);assert(e.mapId==566&&e.raceMask==0);}
 assert(find(1103,3820).x==2523.69f&&find(1104,3820).y==1539.42f);
 // 4.942 the Strand of the Ancients script graveyards (BG_SA_GYEntries), neutral in zone 4384.
 for(unsigned id=1346;id<=1350;++id){const auto&e=find(id,4384);assert(e.mapId==607&&e.raceMask==0);}
 assert(find(1350,4384).x==1457.19f&&find(1349,4384).y==-189.784f);
 printf("PASS 704 exact zone/team joins from 582 authored positions; neutral=573 Alliance=66 Horde=65; finite bounds, map/xyz preservation, no missing IDs, zone-specific eligibility retained\n");
}
