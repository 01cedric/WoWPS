#include "game/local_ab_graveyard_policy.hpp"
#include "game/local_graveyard_sites.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <vector>
using namespace wowee::game;
struct Site { uint32_t id, mapId; float x,y,z; };
int main() {
    std::vector<Site> sites={{898,529,10,0,0},{899,529,-10,0,0},
        {895,529,1,0,0},{894,529,-1,0,0},{893,529,0,2,0},
        {897,529,0,-2,0},{896,529,0,3,0}};
    LocalArathiBasin state;
    const auto select=[&](LocalAbTeam side,float x=0,float y=0){
        return localAbNearestControlledGraveyard(state,side,x,y,sites);};
    assert(!select(LocalAbTeam::Alliance));assert(state.start(7));
    assert(select(LocalAbTeam::Alliance)==898&&select(LocalAbTeam::Horde)==899);
    assert(state.click(0,LocalAbTeam::Alliance)==LocalAbClick::Claimed);
    assert(select(LocalAbTeam::Alliance)==898); // Contested is not a graveyard.
    assert(state.advance(60000));assert(select(LocalAbTeam::Alliance)==895);
    assert(select(LocalAbTeam::Horde)==899); // Enemy node never eligible.
    assert(state.click(1,LocalAbTeam::Alliance)==LocalAbClick::Claimed);
    assert(state.advance(60000));assert(select(LocalAbTeam::Alliance)==895); // Node tie keeps first.
    assert(select(LocalAbTeam::Alliance,-1)==894);
    sites[0].x=1;assert(select(LocalAbTeam::Alliance)==898); // Start wins equal distance.
    sites[0].x=10;
    assert(state.click(0,LocalAbTeam::Horde)==LocalAbClick::Assaulted);
    assert(select(LocalAbTeam::Alliance,1)==894); // Lost node is excluded immediately.
    assert(state.click(0,LocalAbTeam::Alliance)==LocalAbClick::Defended);
    assert(select(LocalAbTeam::Alliance,1)==895);
    const auto original=sites;
    sites.erase(sites.begin()+2);assert(!select(LocalAbTeam::Alliance));sites=original;
    sites.push_back(sites[2]);assert(!select(LocalAbTeam::Alliance));sites=original;
    sites[2].mapId=489;assert(!select(LocalAbTeam::Alliance));sites=original;
    sites[2].z=std::numeric_limits<float>::quiet_NaN();assert(!select(LocalAbTeam::Alliance));sites=original;
    assert(!select(LocalAbTeam::Neutral));
    assert(!select(LocalAbTeam::Alliance,std::numeric_limits<float>::infinity()));
    assert(state.advance(10000000));assert(state.finished()&&!select(LocalAbTeam::Alliance));
    // Exercise the actual checked-in zone/team coordinate join, not just
    // synthetic sites. Static race masks must not override dynamic ownership.
    const auto realSites=buildPinnedLocalGraveyards();
    LocalArathiBasin real;assert(real.start(8));
    for(size_t side=0;side<2;++side) {
        const auto team=static_cast<LocalAbTeam>(side);
        const auto id=kLocalAbStartingGraveyards[side];
        const auto start=std::find_if(realSites.begin(),realSites.end(),[&](const auto& s){return s.id==id;});
        assert(start!=realSites.end());
        assert(localAbNearestControlledGraveyard(real,team,start->x,start->y,realSites)==id);
    }
    // Horde captures Stables even though the static zone link is Alliance.
    assert(real.click(0,LocalAbTeam::Horde)==LocalAbClick::Claimed);
    assert(real.advance(60000));
    const auto stables=std::find_if(realSites.begin(),realSites.end(),[](const auto& s){return s.id==895;});
    assert(stables!=realSites.end());
    assert(localAbNearestControlledGraveyard(real,LocalAbTeam::Horde,stables->x,stables->y,realSites)==895);
    assert(localAbNearestControlledGraveyard(real,LocalAbTeam::Alliance,stables->x,stables->y,realSites)==898);
    puts("PASS AB controlled graveyard policy: own occupied nodes, start fallback, XY nearest/ties, assault/defense, invalid and missing data fail closed, finished exclusion; not guide/queue integration");
}
