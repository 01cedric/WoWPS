#include "game/local_stable_owner_snapshot.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
// Small authored LE byte harness, not actual Realm/UDP/installed FrameXML.
struct Writer {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v){bytes.push_back(v);}
    void u16(uint16_t v){u8(uint8_t(v));u8(uint8_t(v>>8));}
    void u32(uint32_t v){u16(uint16_t(v));u16(uint16_t(v>>16));}
    void u64(uint64_t v){u32(uint32_t(v));u32(uint32_t(v>>32));}
};
struct Reader {
    const std::vector<uint8_t>& bytes;size_t offset=0,size;bool valid=true;
    explicit Reader(const std::vector<uint8_t>& b):bytes(b),size(b.size()){}
    uint8_t u8(){if(offset>=size){valid=false;return 0;}return bytes[offset++];}
    uint16_t u16(){const auto a=u8();return uint16_t(a)|(uint16_t(u8())<<8);}
    uint32_t u32(){const auto a=u16();return uint32_t(a)|(uint32_t(u16())<<16);}
    uint64_t u64(){const auto a=u32();return uint64_t(a)|(uint64_t(u32())<<32);}
    bool done()const{return valid&&offset==size;}
};
LocalStablePetInfo pet(uint32_t number,LocalStablePetType type=LocalStablePetType::Hunter) {
    LocalStablePetInfo p;p.petNumber=number;p.creatureId=30+number;p.level=80;p.reactState=2;p.type=type;p.name="Pet";
    p.actionBar="private action bar";p.mana=123;p.health=0;return p;
}
int main() {
    LocalStableSlotPrices prices;prices.prices={123u,0u,77u,999u};
    LocalStableOwnerView context;context.owner=1;context.master=8800;context.revision=7;
    context.positionRevision=3;context.requestId=9;
    LocalPetStable stable;stable.maxStabledPets=1;stable.currentPet=pet(10,LocalStablePetType::Summon);
    stable.unslottedPets={pet(20)};stable.stabledPets[0]=pet(30);stable.stabledPets[3]=pet(40);
    LocalStableOwnerView view;assert(projectLocalStableOwnerView(stable,prices,context,view));
    assert(view.nextSlotPrice==0&&view.pets.size()==3&&view.pets[0].petNumber==10&&view.pets[0].active);
    assert(view.pets[1].petNumber==30&&!view.pets[1].active&&view.pets[2].petNumber==40);
    auto initialWorld=view;initialWorld.positionRevision=0;
    assert(validLocalStableOwnerView(initialWorld)&&localStableViewCurrent(initialWorld,context.owner,context.master,
        context.map,context.instance,0,context.requestId,context.revision,false));
    assert(!localStableViewCurrent(initialWorld,context.owner,context.master,
        context.map,context.instance,1,context.requestId,context.revision,false));
    stable.currentPet.reset();assert(projectLocalStableOwnerView(stable,prices,context,view));
    assert(view.pets[0].petNumber==20&&view.pets[0].active); // Dead saved Hunter still listed by source.
    stable.unslottedPets.push_back(pet(21));assert(projectLocalStableOwnerView(stable,prices,context,view));
    assert(view.pets.size()==2&&!view.pets[0].active); // Multiple unslotted pets are not exposed.
    stable.unslottedPets={pet(20,LocalStablePetType::Summon)};
    assert(projectLocalStableOwnerView(stable,prices,context,view)&&view.pets.size()==2&&!view.pets[0].active);
    stable.maxStabledPets=4;assert(projectLocalStableOwnerView(stable,prices,context,view)&&!view.nextSlotPrice);
    const auto good=view;
    LocalPetStable dense;dense.currentPet=pet(90,LocalStablePetType::Summon);
    for(unsigned i=0;i<4;++i)dense.stabledPets[i]=pet(100+i);
    LocalStableOwnerView projected;
    assert(projectLocalStableOwnerView(dense,prices,context,projected)&&projected.pets.size()==5);
    assert(projected.purchasedSlots==0&&projected.pets.front().petNumber==90&&projected.pets.front().active);
    for(unsigned i=0;i<4;++i)assert(projected.pets[i+1].petNumber==100+i&&!projected.pets[i+1].active);
    stable.stabledPets[0]->petNumber=40;assert(!projectLocalStableOwnerView(stable,prices,context,view)&&view==good);
    Writer wire;assert(writeLocalStableOwnerView(wire,good));
    Reader reader(wire.bytes);LocalStableOwnerView decoded;assert(readLocalStableOwnerView(reader,decoded)&&decoded==good);
    for(size_t size=0;size<wire.bytes.size();++size) {
        std::vector<uint8_t> cut(wire.bytes.begin(),wire.bytes.begin()+ptrdiff_t(size));Reader shortReader(cut);
        auto out=good;assert(!readLocalStableOwnerView(shortReader,out)&&out==good);
    }
    for(unsigned mode=0;mode<5;++mode) {
        auto bad=wire.bytes;
        if(mode==0)bad.push_back(0);if(mode==1)bad[41]=2;if(mode==2)bad[42]=6;
        if(mode==3)bad.back()=0;if(mode==4)bad[40]=5;
        Reader badReader(bad);auto out=good;assert(!readLocalStableOwnerView(badReader,out)&&out==good);
    }
    auto large=context;large.purchasedSlots=0;large.nextSlotPrice=123;
    for(unsigned i=0;i<5;++i)large.pets.push_back({i+1,30,80,std::string(65535,'x'),i==0});
    Writer longWire;assert(writeLocalStableOwnerView(longWire,large)&&longWire.bytes.size()==kLocalStableOwnerMaxBytes);
    Reader longReader(longWire.bytes);assert(readLocalStableOwnerView(longReader,decoded)&&decoded==large);
    auto invalid=large;invalid.pets[0].name.push_back('x');Writer refused;refused.u8(99);
    assert(!writeLocalStableOwnerView(refused,invalid)&&refused.bytes==std::vector<uint8_t>{99});
    invalid=large;invalid.pets[0].active=false;assert(!validLocalStableOwnerView(invalid));
    invalid=large;invalid.pets[1].active=true;assert(!validLocalStableOwnerView(invalid));
    invalid=large;invalid.pets[1].petNumber=1;assert(!validLocalStableOwnerView(invalid));
    invalid=large;invalid.pets[1].name="nul"+std::string(1,char(0));assert(!validLocalStableOwnerView(invalid));
    assert(localStableViewCurrent(good,1,8800,0,0,3,9,7,false));
    assert(!localStableViewCurrent(good,2,8800,0,0,3,9,7,false));
    assert(!localStableViewCurrent(good,1,999,0,0,3,9,7,false));
    assert(!localStableViewCurrent(good,1,8800,1,0,3,9,7,false));
    assert(!localStableViewCurrent(good,1,8800,0,1,3,9,7,false));
    assert(!localStableViewCurrent(good,1,8800,0,0,4,9,7,false));
    assert(!localStableViewCurrent(good,1,8800,0,0,3,10,7,false));
    assert(!localStableViewCurrent(good,1,8800,0,0,3,9,8,false));
    assert(!localStableViewCurrent(good,1,8800,0,0,3,9,7,true));
    LocalStableOwnerView closed;closed.owner=1;closed.requestId=9;closed.revision=8;
    assert(validLocalStableOwnerView(closed)&&localStableViewCurrent(closed,1,8800,0,0,3,9,7,false));
    Writer closeWire;assert(writeLocalStableOwnerView(closeWire,closed));Reader closeReader(closeWire.bytes);
    assert(readLocalStableOwnerView(closeReader,decoded)&&decoded==closed);
    closed.purchasedSlots=1;assert(!validLocalStableOwnerView(closed));
    std::cout<<"PASS stable owner projection/codec pure component: Source row priority/order, no unslotted roster leakage, long names lossless, all small truncations and malformed fields atomic, owner/master/world/request/revision/loading guards; authored byte harness, no Realm/UDP/UI integration\n";
}
