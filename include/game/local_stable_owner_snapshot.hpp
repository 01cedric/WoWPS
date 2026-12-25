#pragma once
#include "game/local_pet_stable.hpp"
#include "game/local_stable_slot_prices.hpp"

namespace wowee::game {
// AC4e80596 NPCHandler::SendStablePet projection, with separate local
// recipient/request/world context. Not the durable save or an ActorGUID deck.
struct LocalStablePetRow {
    uint32_t petNumber=0,creatureId=0,level=0;
    std::string name;
    bool active=false;
    bool operator==(const LocalStablePetRow&) const = default;
};
struct LocalStableOwnerView {
    uint64_t owner=0,master=0,revision=0;
    uint32_t map=0,instance=0,positionRevision=0,requestId=0;
    uint8_t purchasedSlots=0;
    std::optional<uint32_t> nextSlotPrice;
    std::vector<LocalStablePetRow> pets;
    bool operator==(const LocalStableOwnerView&) const = default;
};
inline constexpr size_t kLocalStableOwnerMaxBytes=47+5*(15+65535);
inline bool validLocalStableOwnerView(const LocalStableOwnerView& v) {
    if(!v.owner||!v.revision||!v.requestId||v.purchasedSlots>4||v.pets.size()>5)return false;
    if(!v.master)return !v.map&&!v.instance&&!v.positionRevision&&!v.purchasedSlots&&
        !v.nextSlotPrice&&v.pets.empty();
    // Fresh LocalRealm players legitimately begin at positionRevision0;
    // identity/request/snapshot revision remain nonzero and world matching exact.
    if(v.instance>65535||(v.purchasedSlots==4&&v.nextSlotPrice))return false;
    if(v.pets.size()==5&&!v.pets.front().active)return false;
    std::unordered_set<uint32_t> numbers;
    for(size_t i=0;i<v.pets.size();++i) {
        const auto& pet=v.pets[i];
        if(!pet.petNumber||!pet.creatureId||!pet.level||pet.level>80||pet.name.size()>65535||
           pet.name.find(char(0))!=std::string::npos||!numbers.insert(pet.petNumber).second||
           (pet.active&&i!=0))return false;
    }
    return true;
}
inline bool projectLocalStableOwnerView(const LocalPetStable& stable,const LocalStableSlotPrices& prices,
    LocalStableOwnerView context,LocalStableOwnerView& out) {
    if(!validLocalPetStable(stable)||!context.master)return false;
    context.pets.clear();context.purchasedSlots=uint8_t(stable.maxStabledPets);
    context.nextSlotPrice=prices.nextPrice(stable.maxStabledPets);
    const auto append=[&](const LocalStablePetInfo& pet,bool active) {
        context.pets.push_back({pet.petNumber,pet.creatureId,pet.level,pet.name,active});
    };
    if(stable.currentPet)append(*stable.currentPet,true);
    else if(const auto* hunter=stable.unslottedHunterPet())append(*hunter,true);
    // The source walks all four positions, even if a stored row is beyond
    // MaxStabledPets. Presentation order never becomes stable-slot authority.
    for(const auto& pet:stable.stabledPets)if(pet)append(*pet,false);
    if(!validLocalStableOwnerView(context))return false;
    out=std::move(context);return true;
}
inline bool localStableViewCurrent(const LocalStableOwnerView& v,uint64_t owner,uint64_t master,
    uint32_t map,uint32_t instance,uint32_t positionRevision,uint32_t requestId,
    uint64_t minimumRevision,bool loading) {
    if(loading||!validLocalStableOwnerView(v)||v.owner!=owner||v.requestId!=requestId||
       v.revision<minimumRevision)return false;
    if(!v.master)return true; // Recipient/request-bound canonical revocation.
    return v.master==master&&v.map==map&&v.instance==instance&&v.positionRevision==positionRevision;
}
template<class Writer> bool writeLocalStableOwnerView(Writer& w,const LocalStableOwnerView& v) {
    if(!validLocalStableOwnerView(v))return false;
    w.u64(v.owner);w.u64(v.master);w.u64(v.revision);
    w.u32(v.map);w.u32(v.instance);w.u32(v.positionRevision);w.u32(v.requestId);
    w.u8(v.purchasedSlots);w.u8(v.nextSlotPrice?1:0);if(v.nextSlotPrice)w.u32(*v.nextSlotPrice);
    w.u8(uint8_t(v.pets.size()));
    for(const auto& pet:v.pets) {
        w.u32(pet.petNumber);w.u32(pet.creatureId);w.u32(pet.level);
        w.u16(uint16_t(pet.name.size()));for(unsigned char c:pet.name)w.u8(c);
        w.u8(pet.active?1:2);
    }
    return true;
}
template<class Reader> bool readLocalStableOwnerView(Reader& r,LocalStableOwnerView& out) {
    LocalStableOwnerView v;v.owner=r.u64();v.master=r.u64();v.revision=r.u64();
    v.map=r.u32();v.instance=r.u32();v.positionRevision=r.u32();v.requestId=r.u32();
    v.purchasedSlots=r.u8();const auto price=r.u8();if(price>1)return false;
    if(price)v.nextSlotPrice=r.u32();const auto count=r.u8();
    if(!r.valid||r.offset>r.size||count>5||count>(r.size-r.offset)/15)return false;
    v.pets.reserve(count);
    for(unsigned i=0;i<count;++i) {
        LocalStablePetRow pet;pet.petNumber=r.u32();pet.creatureId=r.u32();pet.level=r.u32();
        const auto size=r.u16();
        if(!r.valid||r.offset>r.size||size>r.size-r.offset||r.size-r.offset-size<1)return false;
        pet.name.reserve(size);for(unsigned j=0;j<size;++j)pet.name.push_back(char(r.u8()));
        const auto flag=r.u8();if(flag!=1&&flag!=2)return false;pet.active=flag==1;
        v.pets.push_back(std::move(pet));
    }
    if(!r.done()||!validLocalStableOwnerView(v))return false;
    out=std::move(v);return true;
}
}
