#include "game/local_battleground_import.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace wowee::game;
namespace pipeline = wowee::pipeline;
static pipeline::DBCFile dbc(const std::vector<std::vector<uint32_t>>& rows, uint32_t fields) {
    std::vector<uint8_t> bytes{'W','D','B','C'};
    const auto word = [&](uint32_t v) { for(unsigned i=0;i<4;++i) bytes.push_back(uint8_t(v>>(8*i))); };
    word(uint32_t(rows.size()));word(fields);word(fields*4);word(1);
    for(const auto& r:rows){assert(r.size()==fields);for(auto v:r)word(v);}bytes.push_back(0);
    pipeline::DBCFile out;assert(out.load(bytes));return out;
}
int main(){
    std::vector<uint32_t> type(32);type[0]=2;type[1]=489;type[9]=3;type[28]=10;type[30]=10;type[31]=80;
    std::vector<LocalMapDefinition> maps{{489,3,20,0,"Warsong fixture"}};
    auto types=dbc({type},32);auto diff=dbc({{1,489,0,10,19,0},{2,489,7,80,80,0}},6);
    std::vector<LocalBgProfile> profiles;std::vector<LocalBgBattlemaster> bindings;std::string error;
    assert(importLocalBattlegroundContent(types,diff,maps,profiles,bindings,error));
    assert(profiles.size()==1&&profiles[0].id==2&&profiles[0].minTeam==5&&profiles[0].maxTeam==10);
    assert(profiles[0].brackets.size()==2&&profiles[0].brackets[1].minLevel==80);
    assert(profiles[0].start[0].map==489&&profiles[0].start[0].x==1523.81f&&profiles[0].start[1].x==933.331f);
    assert(!bindings.empty());for(const auto& b:bindings)assert(b.profile==2);
    const auto unchangedProfiles=profiles.size(),unchangedBindings=bindings.size();
    auto wrongType=type;wrongType[9]=4;auto wrongTypes=dbc({wrongType},32);
    assert(!importLocalBattlegroundContent(wrongTypes,diff,maps,profiles,bindings,error));
    assert(profiles.size()==unchangedProfiles&&bindings.size()==unchangedBindings&&profiles[0].id==2);
    auto wrongMap=type;wrongMap[1]=529;auto wrongMaps=dbc({wrongMap},32);
    assert(!importLocalBattlegroundContent(wrongMaps,diff,maps,profiles,bindings,error));
    auto duplicate=dbc({type,type},32);assert(!importLocalBattlegroundContent(duplicate,diff,maps,profiles,bindings,error));
    auto overlap=dbc({{1,489,0,10,19,0},{2,489,1,19,29,0}},6);
    assert(!importLocalBattlegroundContent(types,overlap,maps,profiles,bindings,error));
    auto duplicateBracket=dbc({{1,489,0,10,19,0},{2,489,0,20,29,0}},6);
    assert(!importLocalBattlegroundContent(types,duplicateBracket,maps,profiles,bindings,error));
    auto tooWide=dbc({{1,489,0,10,81,0}},6);assert(!importLocalBattlegroundContent(types,tooWide,maps,profiles,bindings,error));
    auto wrongWidth=dbc({std::vector<uint32_t>(33)},33);
    assert(!importLocalBattlegroundContent(wrongWidth,diff,maps,profiles,bindings,error));
    auto noBrackets=dbc({{1,529,0,10,19,0}},6);assert(!importLocalBattlegroundContent(types,noBrackets,maps,profiles,bindings,error));
    assert(!importLocalBattlegroundContent(types,diff,{},profiles,bindings,error));
    auto arenaType=type;arenaType[0]=4;arenaType[1]=559;arenaType[9]=4;arenaType[30]=80;
    auto second=arenaType;second[0]=5;second[1]=562;
    auto pool=arenaType;pool[0]=6;pool[2]=562;
    auto arenaTypes=dbc({pool,type,second,arenaType},32); // Pool may precede its venues.
    auto arenaDiff=dbc({{1,489,0,10,19,0},{2,489,7,80,80,0},{3,559,0,80,80,0},{4,562,0,80,80,0}},6);
    auto arenaMaps=maps;arenaMaps.push_back({559,4,10,0,"Nagrand authored"});arenaMaps.push_back({562,4,10,0,"Blade authored"});
    assert(importLocalBattlegroundContent(arenaTypes,arenaDiff,arenaMaps,profiles,bindings,error));
    const auto admitted=std::find_if(profiles.begin(),profiles.end(),[](const auto& p){return p.id==6;});
    assert(profiles.size()==4&&admitted!=profiles.end()&&!admitted->map&&admitted->arena&&admitted->pool.size()==2);
    assert(admitted->pool[0].profile==4&&admitted->pool[0].weight==1&&admitted->pool[1].profile==5&&admitted->pool[1].weight==1);
    assert(admitted->brackets.size()==1&&admitted->brackets.front().minLevel==80);
    assert(std::any_of(bindings.begin(),bindings.end(),[](const auto& b){return b.profile==6;}));
    const auto preservedProfiles=profiles.size(),preservedBindings=bindings.size();
    for(unsigned malformed=0;malformed<5;++malformed){auto badPool=pool;
        if(malformed==0)badPool[2]=559;
        if(malformed==1)badPool[2]=572;
        if(malformed==2){badPool[2]=0;badPool[3]=562;}
        if(malformed==3)badPool[9]=3;
        if(malformed==4)badPool[1]=badPool[2]=0;
        auto badTypes=dbc({badPool,type,second,arenaType},32);
        assert(!importLocalBattlegroundContent(badTypes,arenaDiff,arenaMaps,profiles,bindings,error));
        assert(profiles.size()==preservedProfiles&&bindings.size()==preservedBindings);
    }
    std::puts("PASS authored All Arenas DBC map list, pinned weights/battlemaster bindings, pool-before-venue order, no fictitious map/start, and transactional malformed/missing venue refusal");
    std::puts("PASS authored32/6-field DBC admission, pinned WSG sites/bindings, exact bounds and transactional malformed-table refusal");
    return 0;
}
