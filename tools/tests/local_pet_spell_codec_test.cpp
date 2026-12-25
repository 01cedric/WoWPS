#include "game/local_pet_spell_codec.hpp"
#include "game/local_pet_stable_codec.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
struct Writer {
    std::vector<uint8_t> bytes;
    void u8(uint8_t v){bytes.push_back(v);}
    void u16(uint16_t v){u8(v);u8(v>>8);}
    void u32(uint32_t v){u16(v);u16(v>>16);}
};
struct Reader {
    const std::vector<uint8_t>& bytes;size_t offset=0,size;bool valid=true;
    explicit Reader(const std::vector<uint8_t>& data):bytes(data),size(data.size()){}
    uint8_t u8(){if(offset>=size){valid=false;return 0;}return bytes[offset++];}
    uint16_t u16(){const auto a=u8();const auto b=u8();return uint16_t(a|(uint16_t(b)<<8));}
    uint32_t u32(){const auto a=u16();const auto b=u16();return uint32_t(a)|(uint32_t(b)<<16);}
};
int main() {
    std::vector<LocalPetSavedSpell> rows{{42,pet::ActionType::Enabled},{43,pet::ActionType::Disabled},{44,pet::ActionType(255)}};
    Writer w;assert(writeLocalPetSavedSpells(w,rows));
    Reader r(w.bytes);std::vector<LocalPetSavedSpell> decoded;
    assert(readLocalPetSavedSpells(r,decoded)&&decoded==rows&&r.offset==r.size);
    for(size_t length=0;length<w.bytes.size();++length) {
        auto truncated=w.bytes;truncated.resize(length);Reader bad(truncated);
        auto retained=rows;assert(!readLocalPetSavedSpells(bad,retained)&&retained==rows);
    }
    auto duplicate=rows;duplicate.push_back(rows.front());Writer untouched;
    assert(!writeLocalPetSavedSpells(untouched,duplicate)&&untouched.bytes.empty());
    auto zero=rows;zero.front().id=0;assert(!writeLocalPetSavedSpells(untouched,zero));
    Writer raw;raw.u16(2);raw.u32(42);raw.u8(193);raw.u32(42);raw.u8(129);
    Reader bad(raw.bytes);decoded=rows;assert(!readLocalPetSavedSpells(bad,decoded)&&decoded==rows);
    Writer empty;assert(writeLocalPetSavedSpells(empty,{}));Reader er(empty.bytes);
    assert(readLocalPetSavedSpells(er,decoded)&&decoded.empty());
    LocalStablePetInfo info;info.petNumber=1;info.creatureId=416;info.level=80;
    info.type=LocalStablePetType::Summon;info.name="SavedImp";info.savedSpells=rows;
    LocalPetStable stable;stable.currentPet=info;stable.maxStabledPets=1;
    auto second=info;second.petNumber=2;stable.stabledPets[0]=second;
    auto third=info;third.petNumber=3;stable.unslottedPets.push_back(third);
    Writer stable68;assert(writeLocalPetStable(stable68,stable,true));
    Reader sr(stable68.bytes);LocalPetStable restored;
    assert(readLocalPetStable(sr,restored,true)&&restored==stable&&sr.offset==sr.size);
    for(size_t length=0;length<stable68.bytes.size();++length) {
        auto truncated=stable68.bytes;truncated.resize(length);Reader badStable(truncated);
        auto retained=stable;assert(!readLocalPetStable(badStable,retained,true)&&retained==stable);
    }
    Writer stable67;assert(writeLocalPetStable(stable67,stable,false));
    Reader legacy(stable67.bytes);assert(readLocalPetStable(legacy,restored,false));
    auto expectedLegacy=stable;expectedLegacy.currentPet->savedSpells.clear();
    expectedLegacy.stabledPets[0]->savedSpells.clear();expectedLegacy.unslottedPets[0].savedSpells.clear();
    assert(restored==expectedLegacy&&legacy.offset==legacy.size);
    std::cout<<"PASS private pet spell codec roundtrip, truncation, duplicates and output retention\n";
}
