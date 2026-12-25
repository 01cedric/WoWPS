#pragma once
#include "game/local_gameplay.hpp"
#include <cmath>
namespace wowee::game {
// A unit's standing on a creature's list from its amount, the victim's (tank's) amount, the highest amount, whether it is
// the victim, and whether it stands within melee reach (4.5 yd: the 110 % pull threshold, else 130 %).
inline LocalNpcThreatView localThreatStanding(uint64_t viewer,uint64_t amount,uint64_t tank,uint64_t highest,bool victim,bool withinMelee) {
    LocalNpcThreatView view;view.viewerGuid=viewer;
    if(!amount||!tank)return view;
    view.amount=amount;view.present=true;
    view.rawBasisPoints=uint32_t(std::min(uint64_t(1000000),amount*10000/tank));
    if(victim){view.status=highest>tank?2:3;view.scaledBasisPoints=10000;}
    else {
        const uint64_t threshold=withinMelee?110:130;
        view.status=amount>=tank?1:0;
        view.scaledBasisPoints=uint16_t(std::min(uint64_t(10000),amount*1000000/(tank*threshold)));
    }
    return view;
}
inline LocalNpcThreatView localThreatView(const LocalRealmNpc& n,const LocalRealmPlayer& p) {
    LocalNpcThreatView view;view.viewerGuid=p.guid;
    if(n.dead||p.dead||p.mapId!=n.mapId||p.instanceId!=n.instanceId)return view;
    if(n.playerThreat.viewerGuid==p.guid)return n.playerThreat;
    uint64_t amount=0,tank=0,highest=0;
    for(const auto& e:n.threat) {
        if(e.guid==p.guid)amount=e.amount;
        if(e.guid==n.targetGuid)tank=e.amount;
        highest=std::max(highest,e.amount);
    }
    const double dx=double(n.x)-p.x,dy=double(n.y)-p.y,dz=double(n.z)-p.z;
    return localThreatStanding(p.guid,amount,tank,highest,n.targetGuid==p.guid,dx*dx+dy*dy+dz*dz<=4.5*4.5);
}
// P20 LAN268 any unit's standing on a creature's list as the threat list (ThreatLists, SMSG_THREAT_UPDATE) gives it - a party
// member, a pet, the player: the list's victim is the tank. `withinMelee` is the unit within 4.5 yd of the creature.
inline LocalNpcThreatView localThreatViewFromList(const LocalNpcThreatList& list,uint64_t unit,bool withinMelee) {
    uint64_t amount=0,tank=0,highest=0;
    for(const auto& e:list.entries) {
        if(e.guid==unit)amount=e.amount;
        if(e.guid==list.victim)tank=e.amount;
        highest=std::max(highest,e.amount);
    }
    return localThreatStanding(unit,amount,tank,highest,list.victim==unit,withinMelee);
}
}
