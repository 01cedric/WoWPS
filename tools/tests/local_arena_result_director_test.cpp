#include "game/local_battleground.hpp"
#include "game/local_battleground_snapshot.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
struct Fixture {
    LocalBattlegroundDirector d;std::vector<LocalBgActor> actors;std::string error;uint64_t id=0;
    explicit Fixture(uint8_t size=2,bool arena=true) {
        LocalBgProfile p;p.id=4;p.map=arena?559:489;p.arena=arena;
        p.minTeam=arena?0:2;p.maxTeam=arena?5:2;p.preparationMs=1000;p.brackets={{80,80}};
        p.start={{{p.map,0,0,0,0},{p.map,1,0,0,0}}};assert(d.install({p},error));
        for(uint64_t guid=1;guid<=size*2;++guid){LocalBgActor a;a.guid=guid;a.level=80;
            a.faction=arena?0:guid<=size?0:1;a.online=a.human=a.alive=true;actors.push_back(a);}
        for(const auto& a:actors)assert(d.join(a.guid,4,arena?size:0,false,{a.guid},0,actors,error));
        assert(d.update(0,actors,error));id=d.matches().front().id;
        const auto rows=d.matches().front().players;
        for(const auto& p:rows)assert(d.answer(p.guid,id,true,1,actors,error));
        for(const auto& p:rows)assert(d.acknowledgeEntry(p.guid,id));
        assert(d.update(1001,actors,error));assert(d.matches().front().phase==LocalBgPhase::Active);
    }
    void killSide(uint8_t side){for(const auto& p:d.matches().front().players)if(p.team==side)actors[p.guid-1].alive=false;}
};
int main(){
    for(uint8_t size:{2,3,5})for(uint8_t deadSide:{0,1}){
        Fixture f(size);f.killSide(deadSide);assert(f.d.evaluateArena(f.id,1002,f.actors));
        const auto& m=f.d.matches().front();assert(m.phase==LocalBgPhase::Finished&&m.winner==1-deadSide&&m.removeAt==121002);
        auto view=localBgOwnerView(f.d,1,1002);assert(validLocalBgOwnerView(view)&&view.players.size()==size*2);
        const auto rev=f.d.revision();assert(!f.d.evaluateArena(f.id,1003,f.actors)&&f.d.revision()==rev);
        assert(f.d.update(121001,f.actors,f.error)&&!f.d.matches().empty());
        assert(f.d.update(121002,f.actors,f.error)&&f.d.matches().empty());
    }
    {Fixture f;f.killSide(0);f.killSide(1);assert(f.d.evaluateArena(f.id,1002,f.actors));assert(f.d.matches().front().winner==1);}
    {Fixture f;assert(!f.d.evaluateArena(f.id,1001+LocalBattlegroundDirector::ArenaActiveMs-1,f.actors));
     assert(f.d.evaluateArena(f.id,1001+LocalBattlegroundDirector::ArenaActiveMs,f.actors));assert(f.d.matches().front().winner==2);}
    {Fixture f;const auto rows=f.d.matches().front().players;std::vector<uint64_t> side;
     for(const auto& p:rows)if(p.team==0)side.push_back(p.guid);
     assert(!f.d.leaveMatch(999,f.id,1002,f.actors,f.error));
     assert(f.d.leaveMatch(side[0],f.id,1002,f.actors,f.error)&&!f.d.match(side[0]));
     assert(f.d.matches().front().phase==LocalBgPhase::Active);
     assert(f.d.leaveMatch(side[1],f.id,1003,f.actors,f.error));assert(f.d.matches().front().winner==1);
     assert(f.d.matches().front().players.size()==4);}
    {Fixture f;for(const auto& p:f.d.matches().front().players)if(p.team==0)f.actors[p.guid-1].online=false;
     assert(f.d.update(1002,f.actors,f.error));assert(f.d.matches().front().phase==LocalBgPhase::Finished&&f.d.matches().front().winner==1);}
    {Fixture f;for(auto& a:f.actors)a.online=false;assert(f.d.update(1002,f.actors,f.error));assert(f.d.matches().empty());}
    {Fixture f(2,false);f.killSide(0);assert(!f.d.evaluateArena(f.id,1002,f.actors));assert(f.d.update(1002,f.actors,f.error));assert(f.d.matches().front().phase==LocalBgPhase::Active);}
    std::cout<<"PASS authored Arena director: 2/3/5 exact winner ordering, duplicate freeze,45min active limit,120s results, current leave/offline versus historical roster, empty cleanup and BG isolation\n";
}
