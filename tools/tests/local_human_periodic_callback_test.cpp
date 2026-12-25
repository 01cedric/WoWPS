#include "game/local_gameplay.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <functional>
#include <iostream>
#include <optional>
#include <vector>

using namespace wowee::game;

struct TickFixture {
#include "actual_periodic_container.inc"
    std::vector<NpcPeriodic> npcPeriodic;
    std::vector<uint64_t> ticks;
    std::function<void(const NpcPeriodic&,LocalRealmPlayer&)> callback;
    bool leaseReady=true, resilienceReady=true;
    LocalRealmPlayer* player(uint64_t guid,const std::vector<LocalRealmPlayer*>& players) {
        const auto it=std::find_if(players.begin(),players.end(),[&](auto* p){return p&&p->guid==guid;});
        return it==players.end()?nullptr:*it;
    }
    bool humanControlLeaseReady(const NpcPeriodic&,const std::vector<LocalRealmPlayer*>&) {return leaseReady;}
    std::optional<float> humanResilienceBonus(const LocalRealmPlayer&,int) {return resilienceReady?std::optional<float>(0):std::nullopt;}
    void humanPeriodicTick(const NpcPeriodic& a,LocalRealmPlayer& p,const std::vector<LocalRealmPlayer*>&) {
        ticks.push_back(a.humanPeriodicGeneration);
        if(callback)callback(a,p);
    }
#include "actual_periodic_tick.inc"
    void add(uint64_t generation,uint32_t remaining=4000,uint32_t next=1000) {
        NpcPeriodic a;a.caster=2;a.target=1;a.spell=40000;a.mapId=489;a.instanceId=7;
        a.remaining=remaining;a.next=next;a.interval=1000;a.humanMatch=9;
        a.humanPeriodicGeneration=generation;npcPeriodic.push_back(a);
    }
};

int main() {
    LocalRealmPlayer target;target.guid=1;target.mapId=489;target.instanceId=7;target.health=100;
    std::vector<LocalRealmPlayer*> players{&target};
    {
        TickFixture f;f.add(1);assert(f.tickHumanPeriodic(4000,players));
        assert((f.ticks==std::vector<uint64_t>{1,1,1,1}));assert(!f.npcPeriodic[0].remaining);
        assert(!f.tickHumanPeriodic(1000,players));assert(f.ticks.size()==4);
    }
    {
        TickFixture f;f.add(1);f.npcPeriodic.shrink_to_fit();const auto capacity=f.npcPeriodic.capacity();
        f.callback=[&](const auto&,auto&){
            f.npcPeriodic.clear();
            for(size_t i=0;i<capacity+64;++i)f.add(100+i);
        };
        assert(f.tickHumanPeriodic(4000,players));assert((f.ticks==std::vector<uint64_t>{1}));
        assert(f.npcPeriodic.capacity()>capacity);
        for(const auto& a:f.npcPeriodic)assert(a.remaining==4000&&a.next==1000);
        f.callback={};assert(f.tickHumanPeriodic(1000,players));
        assert(f.ticks.size()==capacity+65);
    }
    {
        TickFixture f;f.add(1);
        f.callback=[&](const auto&,auto&){f.npcPeriodic.clear();f.add(2,5000,250);};
        assert(f.tickHumanPeriodic(4000,players));assert((f.ticks==std::vector<uint64_t>{1}));
        assert(f.npcPeriodic[0].humanPeriodicGeneration==2&&f.npcPeriodic[0].remaining==5000&&f.npcPeriodic[0].next==250);
        f.callback={};assert(f.tickHumanPeriodic(250,players));assert((f.ticks==std::vector<uint64_t>{1,2}));
        assert(f.npcPeriodic[0].remaining==4750&&f.npcPeriodic[0].next==1000);
    }
    {
        TickFixture f;f.add(1);f.add(2);
        f.callback=[&](const auto&,auto&){f.npcPeriodic[1].remaining=0;};
        assert(f.tickHumanPeriodic(1000,players));assert((f.ticks==std::vector<uint64_t>{1}));
    }
    for(int invalidation=0;invalidation<7;++invalidation) {
        TickFixture f;f.add(1);target.dead=false;target.ghost=false;target.health=100;target.mapId=489;target.instanceId=7;
        players={&target};
        f.callback=[&](const auto&,auto& p){
            switch(invalidation) {
                case 0:p.dead=true;break;
                case 1:p.ghost=true;break;
                case 2:p.health=0;break;
                case 3:p.mapId=0;break;
                case 4:p.instanceId=0;break;
                case 5:f.leaseReady=false;break;
                case 6:players.clear();break;
            }
        };
        assert(f.tickHumanPeriodic(4000,players));assert((f.ticks==std::vector<uint64_t>{1}));
        assert(!f.npcPeriodic[0].remaining);
    }
    target.dead=false;target.ghost=false;target.health=100;target.mapId=489;target.instanceId=7;players={&target};
    {
        TickFixture f;f.add(1);f.resilienceReady=false;
        assert(f.tickHumanPeriodic(4000,players));assert(f.ticks.empty()&&!f.npcPeriodic[0].remaining);
    }
    std::cout<<"PASS actual human periodic scheduler body with controlled vector replacement/reallocation, generation refresh, end ticks and callback admission invalidation; bounded shims, not actual proc/hardware acceptance\n";
}
