#include "game/local_pet_stable.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    LocalPetStable stable;
    auto info=[](uint32_t number,uint32_t entry) {
        LocalStablePetInfo pet;pet.petNumber=number;pet.creatureId=entry;
        pet.type=LocalStablePetType::Hunter;pet.level=80;return pet;
    };
    stable.currentPet=info(10,100);
    for(unsigned i=0;i<4;++i)stable.stabledPets[i]=info(20+i,200+i);
    stable.unslottedPets={info(30,300),info(31,300)};
    for(bool current:{false,true})for(uint32_t entry:{0u,100u,200u,300u}) {
        auto selected=localPetInfoForLoad(stable,entry,10,current);
        assert(selected.first==&*stable.currentPet&&selected.second==LocalPetSaveSlot::Current);
        for(unsigned i=0;i<4;++i) {
            selected=localPetInfoForLoad(stable,entry,20+i,current);
            assert(selected.first==&*stable.stabledPets[i]&&int(selected.second)==int(i+1));
        }
        selected=localPetInfoForLoad(stable,entry,31,current);
        assert(selected.first==&stable.unslottedPets[1]&&selected.second==LocalPetSaveSlot::Unslotted);
        selected=localPetInfoForLoad(stable,entry,99,current);
        assert(!selected.first&&selected.second==LocalPetSaveSlot::Deleted);
    }
    assert(localPetInfoForLoad(stable,300,0,true).first==&*stable.currentPet);
    assert(localPetInfoForLoad(stable,100,0,false).first==&*stable.currentPet);
    assert(localPetInfoForLoad(stable,300,0,false).first==&stable.unslottedPets[0]);
    assert(!localPetInfoForLoad(stable,200,0,false).first); // Entry never selects a stable slot.
    assert(localPetInfoForLoad(stable,0,0,false).first==&*stable.currentPet);
    stable.currentPet.reset();
    assert(!localPetInfoForLoad(stable,300,0,true).first); // Current never falls back.
    assert(localPetInfoForLoad(stable,0,0,false).first==&stable.unslottedPets[0]);
    assert(!stable.unslottedHunterPet());
    stable.unslottedPets.resize(1);assert(stable.unslottedHunterPet()==&stable.unslottedPets[0]);
    stable.unslottedPets[0].type=LocalStablePetType::Summon;assert(!stable.unslottedHunterPet());
    stable.unslottedPets.clear();assert(!localPetInfoForLoad(stable,0,0,false).first);
    for(unsigned slot=0;slot<4;++slot)for(bool hasCurrent:{false,true}) {
        LocalPetStable roster;roster.maxStabledPets=4;
        if(hasCurrent)roster.currentPet=info(10,100);
        roster.stabledPets[slot]=info(20,200);roster.unslottedPets={info(30,300)};
        const auto before=roster;
        assert(localPromoteStablePetForLoad(roster,20));
        assert(roster.currentPet==before.stabledPets[slot]&&roster.stabledPets[slot]==before.currentPet&&
            roster.unslottedPets==before.unslottedPets);
    }
    for(bool hasCurrent:{false,true}) {
        LocalPetStable roster;if(hasCurrent)roster.currentPet=info(10,100);
        roster.unslottedPets={info(30,300),info(31,301),info(32,302)};
        const auto before=roster;assert(localPromoteStablePetForLoad(roster,31));
        assert(roster.currentPet==before.unslottedPets[1]&&roster.unslottedPets[0]==before.unslottedPets[0]&&
            roster.unslottedPets[1]==before.unslottedPets[2]&&roster.unslottedPets.size()==(hasCurrent?3:2));
        if(hasCurrent)assert(roster.unslottedPets.back()==*before.currentPet);
        const auto promoted=roster;assert(localPromoteStablePetForLoad(roster,31)&&roster==promoted);
        assert(!localPromoteStablePetForLoad(roster,99)&&roster==promoted);
        assert(!localRemoveCurrentStablePet(roster,99,LocalPetSaveSlot::Deleted)&&roster==promoted);
        assert(!localRemoveCurrentStablePet(roster,31,LocalPetSaveSlot::FirstStable)&&roster==promoted);
        assert(localRemoveCurrentStablePet(roster,31,LocalPetSaveSlot::Current)&&roster==promoted);
        assert(localRemoveCurrentStablePet(roster,0,LocalPetSaveSlot::Deleted)&&roster==promoted);
        assert(localRemoveCurrentStablePet(roster,0,LocalPetSaveSlot::Unslotted));
        assert(!roster.currentPet&&roster.unslottedPets.back()==*promoted.currentPet);
        assert(localPromoteStablePetForLoad(roster,31));
        assert(localRemoveCurrentStablePet(roster,31,LocalPetSaveSlot::Deleted));
        assert(!localPetInfoForLoad(roster,0,31,false).first);
    }
    std::cout<<"PASS source durable slot transitions: all four stable/current swaps, unslotted preservation/order, no-active removal, deletion, replay and stale-number refusal; no actor/DB/service integration\n";
    std::cout<<"PASS source PetStable selection: explicit number precedence/all slots, current no fallback, entry excludes stabled pets, unslotted order and single hunter gate; no save/actor integration\n";
}
