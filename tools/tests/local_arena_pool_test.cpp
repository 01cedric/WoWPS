#include "game/local_battleground_snapshot.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
static std::vector<LocalBgProfile> profiles(){
    LocalBgProfile a;a.id=4;a.map=559;a.arena=true;a.maxTeam=5;a.preparationMs=1000;a.brackets={{80,80}};
    a.start={{{559,1,2,3,0},{559,4,5,6,1}}};auto b=a;b.id=5;b.map=562;b.preparationMs=2000;
    for(auto& s:b.start)s.map=562;
    auto pool=a;pool.id=6;pool.map=0;pool.start={};pool.pool={{4,1},{5,3}};
    return {pool,b,a};
}
static std::vector<LocalBgActor> actors(){
    std::vector<LocalBgActor> out;for(uint64_t i=1;i<=4;++i){LocalBgActor a;a.guid=i;a.level=80;
        a.online=a.human=a.alive=true;out.push_back(a);}return out;
}
struct Writer {std::vector<uint8_t> bytes;void u8(uint8_t n){bytes.push_back(n);}
    void u32(uint32_t n){for(unsigned i=0;i<4;++i)u8(uint8_t(n>>(i*8)));}
    void u64(uint64_t n){for(unsigned i=0;i<8;++i)u8(uint8_t(n>>(i*8)));}};
struct Reader {const std::vector<uint8_t>& bytes;size_t at=0;bool ok=true;
    uint8_t u8(){if(at>=bytes.size()){ok=false;return 0;}return bytes[at++];}
    uint32_t u32(){uint32_t n=0;for(unsigned i=0;i<4;++i)n|=uint32_t(u8())<<(i*8);return n;}
    uint64_t u64(){uint64_t n=0;for(unsigned i=0;i<8;++i)n|=uint64_t(u8())<<(i*8);return n;}
    bool done()const{return ok&&at==bytes.size();}};
int main(){
    std::string error;
    for(unsigned malformed=0;malformed<8;++malformed){auto rows=profiles();auto& pool=rows.front();
        if(malformed==0)pool.pool[0].profile=6;
        if(malformed==1)pool.pool[0].profile=999;
        if(malformed==2)pool.pool[1].profile=4;
        if(malformed==3)pool.pool[0].weight=0;
        if(malformed==4)pool.map=559;
        if(malformed==5)pool.start[0].x=1;
        if(malformed==6)pool.brackets={{79,80}};
        if(malformed==7)rows[1].arena=false;
        LocalBattlegroundDirector d;assert(!d.install(rows,error)&&d.profiles().empty());
    }
    std::array<unsigned,2> picks{};
    for(uint32_t seed=0;seed<100;++seed){LocalBattlegroundDirector d;assert(d.install(profiles(),error));d.seedArenaRandom(seed);
        auto roster=actors();assert(d.join(1,6,2,false,{1},1000,roster,error));
        auto queued=localBgOwnerView(d,1,1000);assert(validLocalBgOwnerView(queued)&&queued.slots.size()==1&&!queued.slots.front().map);
        Writer w;assert(writeLocalBgOwnerView(w,queued));Reader r{w.bytes};LocalBgOwnerView decoded;
        assert(readLocalBgOwnerView(r,decoded)&&r.done()&&!decoded.slots.front().map);
        auto bad=queued;bad.slots.front().arenaSize=0;assert(!validLocalBgOwnerView(bad));
        for(uint64_t i=2;i<=4;++i)assert(d.join(i,6,2,false,{i},1000,roster,error));
        assert(d.update(1000,roster,error));
        const auto& match=d.matches().front();const auto id=match.id;const auto* venue=d.venue(match);
        std::mt19937 random(seed);const auto expected=std::uniform_int_distribution<uint32_t>(1,4)(random)==1?4u:5u;
        assert(match.key.profile==6&&venue&&match.venueProfile==expected&&venue->id==expected&&!venue->pool.size());
        ++picks[expected==4?0:1];auto invited=localBgOwnerView(d,1,1000);
        assert(validLocalBgOwnerView(invited)&&invited.slots.front().profile==6&&invited.slots.front().map==venue->map);
        bad=invited;bad.slots.front().map=0;assert(!validLocalBgOwnerView(bad));
        const auto preparation=venue->preparationMs;
        for(uint64_t i=1;i<=4;++i)assert(d.answer(i,id,true,1000,roster,error));
        assert(d.matches().front().startAt==1000+preparation);
        for(uint64_t i=1;i<=4;++i)assert(d.acknowledgeEntry(i,id));
        assert(d.update(1000+preparation,roster,error));
        assert(d.matches().front().phase==LocalBgPhase::Active&&d.venue(d.matches().front())->id==expected);
    }
    assert(picks[0]&&picks[1]&&picks[1]>picks[0]); // Exact per-seed assertions above, not a statistical RNG guarantee.
    std::cout<<"PASS Arena pool director/codec: strict references/weights/shared brackets, mapless queued state, exact seeded weighted venue selection across100 seeds, stable queue identity, concrete invitations and venue preparation\n";
}
