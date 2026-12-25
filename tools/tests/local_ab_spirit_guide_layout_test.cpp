#include "game/local_ab_spirit_guide_layout.hpp"
#include "game/local_bg_spirit_snapshot.hpp"
#include "game/local_bg_spirit_channel.hpp"
#include <cassert>
#include <cstdio>
using namespace wowee::game;
struct SpiritWriter {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v){bytes.push_back(v);}
    void u32(uint32_t v){for(unsigned i=0;i<4;++i)u8(uint8_t(v>>(i*8)));}
    void u64(uint64_t v){for(unsigned i=0;i<8;++i)u8(uint8_t(v>>(i*8)));}
};
struct SpiritReader {
    const std::vector<uint8_t>& bytes;size_t at=0;bool valid=true;
    uint8_t u8(){if(at>=bytes.size()){valid=false;return 0;}return bytes[at++];}
    uint32_t u32(){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(u8())<<(i*8);return v;}
    uint64_t u64(){uint64_t v=0;for(unsigned i=0;i<8;++i)v|=uint64_t(u8())<<(i*8);return v;}
    bool done()const{return valid&&at==bytes.size();}
};
int main() {
    for(uint32_t map:{489u,529u}) {
        LocalBgSpiritRequest request{1,0xf130000940000001ULL,7,map,9,2,true,1};
        SpiritWriter wire;assert(writeLocalBgSpiritRequest(wire,request)&&wire.bytes.size()==kLocalBgSpiritRequestBytes);
        SpiritReader reader{wire.bytes};LocalBgSpiritRequest decoded;assert(readLocalBgSpiritRequest(reader,decoded)&&decoded==request);
        LocalBgSpiritView view{1,1,request.guide,7,map,9,2,30000,true,1};
        SpiritWriter viewWire;assert(writeLocalBgSpiritView(viewWire,view)&&viewWire.bytes.size()==kLocalBgSpiritViewBytes);
        SpiritReader viewReader{viewWire.bytes};LocalBgSpiritView decodedView;
        assert(readLocalBgSpiritView(viewReader,decodedView)&&decodedView==view);
        for(size_t n=0;n<wire.bytes.size();++n) {
            std::vector<uint8_t> shortened(wire.bytes.begin(),wire.bytes.begin()+n);SpiritReader shortReader{shortened};
            auto sentinel=request;assert(!readLocalBgSpiritRequest(shortReader,sentinel)&&sentinel==request);
        }
        LocalRealmNpc actor;actor.guid=request.guide;actor.entry=13116;actor.mapId=map;actor.instanceId=9;
        actor.health=100;actor.npcSpiritServicesKnown=true;actor.npcSpiritGuide=true;actor.bgSpiritChannel=true;
        assert(localBgSpiritChannelActive(actor));actor.mapId=530;assert(!localBgSpiritChannelActive(actor));
        request.map=530;assert(!validLocalBgSpiritRequest(request));
    }
    puts("PASS WSG/AB spirit request/view wire roundtrips, all truncated requests preserve output, unsupported map/channel rejected; not actual LAN/renderer acceptance");
    LocalArathiBasin state;
    for(const auto& s:localAbSpiritGuideLayout(state))assert(!s.creatureEntry());
    assert(state.start(1));auto slots=localAbSpiritGuideLayout(state);
    assert(slots[5].graveyard==898&&slots[5].creatureEntry()==13116);
    assert(slots[6].graveyard==899&&slots[6].creatureEntry()==13117);
    for(size_t i=0;i<5;++i) {
        assert(slots[i].graveyard==kLocalAbNodeGraveyards[i]&&!slots[i].creatureEntry());
        assert(state.click(i,i%2?LocalAbTeam::Horde:LocalAbTeam::Alliance)==LocalAbClick::Claimed);
    }
    for(size_t i=0;i<5;++i)assert(!localAbSpiritGuideLayout(state)[i].creatureEntry());
    assert(state.advance(59999));assert(!localAbSpiritGuideLayout(state)[0].creatureEntry());
    assert(state.advance(1));slots=localAbSpiritGuideLayout(state);
    for(size_t i=0;i<5;++i)assert(slots[i].creatureEntry()==13116+i%2);
    assert(state.click(0,LocalAbTeam::Horde)==LocalAbClick::Assaulted);
    assert(!localAbSpiritGuideLayout(state)[0].creatureEntry());
    assert(state.click(0,LocalAbTeam::Alliance)==LocalAbClick::Defended);
    assert(localAbSpiritGuideLayout(state)[0].creatureEntry()==13116);
    assert(state.click(0,LocalAbTeam::Horde)==LocalAbClick::Assaulted);
    assert(state.advance(60000));assert(localAbSpiritGuideLayout(state)[0].creatureEntry()==13117);
    assert(state.advance(10000000));assert(state.finished());
    for(const auto& s:localAbSpiritGuideLayout(state))assert(!s.creatureEntry());
    assert(kLocalAbSpiritGuidePositions[0].x==1200.03f&&kLocalAbSpiritGuidePositions[6].orientation==4.34f);
    puts("PASS AB guide desired layout: two start/five dynamic slots, exact capture boundary, assault/defense/ownership change and terminal exclusion; not actual NPC/queue/relocation integration");
}
