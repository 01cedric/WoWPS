#pragma once
#include "game/local_pet_stable.hpp"

namespace wowee::game {
// Independent durable state. Never encodes an active GUID/epoch or silently
// truncates a source Name/ActionBar through the short network text writer.
template<class Writer> void localWriteStablePetInfo(Writer& w,const LocalStablePetInfo& p,bool withSpells=false) {
    w.u32(p.petNumber);w.u32(p.creatureId);w.u32(p.displayId);w.u32(p.experience);
    w.u32(p.health);w.u32(p.mana);w.u32(p.happiness);w.u32(p.lastSaveTime);w.u32(p.createdBySpellId);
    w.u8(p.level);w.u8(p.reactState);w.u8(uint8_t(p.type));w.u8(p.wasRenamed?1:0);
    for(const auto* text:{&p.name,&p.actionBar}) {
        w.u16(uint16_t(text->size()));for(unsigned char c:*text)w.u8(c);
    }
    if(withSpells)writeLocalPetSavedSpells(w,p.savedSpells);
}
template<class Reader> bool localReadStablePetInfo(Reader& r,LocalStablePetInfo& out,bool withSpells=false) {
    LocalStablePetInfo p;
    p.petNumber=r.u32();p.creatureId=r.u32();p.displayId=r.u32();p.experience=r.u32();
    p.health=r.u32();p.mana=r.u32();p.happiness=r.u32();p.lastSaveTime=r.u32();p.createdBySpellId=r.u32();
    p.level=r.u8();p.reactState=r.u8();p.type=LocalStablePetType(r.u8());
    const auto renamed=r.u8();if(renamed>1)return false;p.wasRenamed=renamed!=0;
    for(auto* text:{&p.name,&p.actionBar}) {
        const auto size=r.u16();
        if(!r.valid||r.offset>r.size||size>r.size-r.offset)return false;
        text->reserve(size);for(unsigned i=0;i<size;++i)text->push_back(char(r.u8()));
    }
    if(withSpells&&!readLocalPetSavedSpells(r,p.savedSpells))return false;
    if(!r.valid||!validLocalStablePetInfo(p))return false;
    out=std::move(p);return true;
}
template<class Writer> bool writeLocalPetStable(Writer& w,const LocalPetStable& stable,bool withSpells=false) {
    if(!validLocalPetStable(stable))return false;
    uint8_t mask=stable.currentPet?1:0;
    for(unsigned i=0;i<4;++i)if(stable.stabledPets[i])mask|=uint8_t(1u<<(i+1));
    w.u8(uint8_t(stable.maxStabledPets));w.u8(mask);
    if(stable.currentPet)localWriteStablePetInfo(w,*stable.currentPet,withSpells);
    for(const auto& pet:stable.stabledPets)if(pet)localWriteStablePetInfo(w,*pet,withSpells);
    w.u16(uint16_t(stable.unslottedPets.size()));
    for(const auto& pet:stable.unslottedPets)localWriteStablePetInfo(w,pet,withSpells);
    return true;
}
template<class Reader> bool readLocalPetStable(Reader& r,LocalPetStable& out,bool withSpells=false) {
    LocalPetStable stable;stable.maxStabledPets=r.u8();const auto mask=r.u8();
    if(!r.valid||stable.maxStabledPets>4||(mask&0xe0))return false;
    if(mask&1) {LocalStablePetInfo pet;if(!localReadStablePetInfo(r,pet,withSpells))return false;stable.currentPet=std::move(pet);}
    for(unsigned i=0;i<4;++i)if(mask&(1u<<(i+1))) {
        LocalStablePetInfo pet;if(!localReadStablePetInfo(r,pet,withSpells))return false;stable.stabledPets[i]=std::move(pet);
    }
    const auto count=r.u16();
    // A record contains 9 u32s, 4 bytes and two u16 lengths even with empty
    // strings. Bound allocation by actual bytes, not an invented class roster.
    if(!r.valid||r.offset>r.size||count>(r.size-r.offset)/44)return false;
    stable.unslottedPets.reserve(count);
    for(unsigned i=0;i<count;++i) {
        LocalStablePetInfo pet;if(!localReadStablePetInfo(r,pet,withSpells))return false;
        stable.unslottedPets.push_back(std::move(pet));
    }
    if(!validLocalPetStable(stable))return false;
    out=std::move(stable);return true;
}
}
