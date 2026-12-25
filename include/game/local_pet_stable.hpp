#pragma once
#include "game/local_pet_spell_codec.hpp"
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <unordered_set>

namespace wowee::game {
// AC 4e80596 PetDefines.h / Pet.cpp::GetLoadPetInfo. This is durable pet
// identity/state, not an active creature GUID or a temporary summon roster.
enum class LocalStablePetType : uint8_t { Summon=0, Hunter=1, Unknown=4 };
enum class LocalPetSaveSlot : int8_t { Deleted=-1, Current=0, FirstStable=1, LastStable=4, Unslotted=100 };
struct LocalStablePetInfo {
    std::vector<LocalPetSavedSpell> savedSpells; // Private durable pet_spell rows, not learned actor admission.
    std::string name,actionBar;
    uint32_t petNumber=0,creatureId=0,displayId=0,experience=0;
    uint32_t health=0,mana=0,happiness=0,lastSaveTime=0,createdBySpellId=0;
    uint8_t level=0,reactState=0;
    LocalStablePetType type=LocalStablePetType::Unknown;
    bool wasRenamed=false;
    bool operator==(const LocalStablePetInfo&) const = default;
};
struct LocalPetStable {
    std::optional<LocalStablePetInfo> currentPet;
    std::array<std::optional<LocalStablePetInfo>,4> stabledPets;
    uint32_t maxStabledPets=0;
    std::vector<LocalStablePetInfo> unslottedPets;
    bool operator==(const LocalPetStable&) const = default;
    bool empty() const {
        if(currentPet||maxStabledPets||!unslottedPets.empty())return false;
        for(const auto& pet:stabledPets)if(pet)return false;
        return true;
    }
    const LocalStablePetInfo* unslottedHunterPet() const {
        return unslottedPets.size()==1&&unslottedPets.front().type==LocalStablePetType::Hunter
            ?&unslottedPets.front():nullptr;
    }
};
inline bool validLocalStablePetInfo(const LocalStablePetInfo& pet) {
    return pet.petNumber&&pet.creatureId&&pet.level&&pet.level<=80&&pet.reactState<=2&&
        (pet.type==LocalStablePetType::Summon||pet.type==LocalStablePetType::Hunter)&&
        pet.name.size()<=65535&&pet.actionBar.size()<=65535&&validLocalPetSavedSpells(pet.savedSpells);
}
inline bool validLocalPetStable(const LocalPetStable& stable) {
    if(stable.maxStabledPets>stable.stabledPets.size()||stable.unslottedPets.size()>65535)return false;
    std::unordered_set<uint32_t> numbers;
    auto valid=[&](const LocalStablePetInfo& pet) {
        return validLocalStablePetInfo(pet)&&numbers.insert(pet.petNumber).second;
    };
    if(stable.currentPet&&!valid(*stable.currentPet))return false;
    for(const auto& pet:stable.stabledPets)if(pet&&!valid(*pet))return false;
    for(const auto& pet:stable.unslottedPets)if(!valid(pet))return false;
    return true;
}
inline std::pair<const LocalStablePetInfo*,LocalPetSaveSlot> localPetInfoForLoad(
    const LocalPetStable& stable,uint32_t petEntry,uint32_t petNumber,bool current) {
    if(petNumber) {
        if(stable.currentPet&&stable.currentPet->petNumber==petNumber)
            return {&*stable.currentPet,LocalPetSaveSlot::Current};
        for(std::size_t slot=0;slot<stable.stabledPets.size();++slot)
            if(stable.stabledPets[slot]&&stable.stabledPets[slot]->petNumber==petNumber)
                return {&*stable.stabledPets[slot],LocalPetSaveSlot(int8_t(slot+1))};
        for(const auto& pet:stable.unslottedPets)if(pet.petNumber==petNumber)
            return {&pet,LocalPetSaveSlot::Unslotted};
    } else if(current) {
        if(stable.currentPet)return {&*stable.currentPet,LocalPetSaveSlot::Current};
    } else if(petEntry) {
        if(stable.currentPet&&stable.currentPet->creatureId==petEntry)
            return {&*stable.currentPet,LocalPetSaveSlot::Current};
        for(const auto& pet:stable.unslottedPets)if(pet.creatureId==petEntry)
            return {&pet,LocalPetSaveSlot::Unslotted};
    } else {
        if(stable.currentPet)return {&*stable.currentPet,LocalPetSaveSlot::Current};
        if(!stable.unslottedPets.empty())return {&stable.unslottedPets.front(),LocalPetSaveSlot::Unslotted};
    }
    return {nullptr,LocalPetSaveSlot::Deleted};
}
// Player::RemovePet's metadata transition. A zero number is its no-active-pet
// case (for example mounted): only NOT_IN_SLOT moves the remembered current.
// Stable slots are deliberately handled by swaps, not by this removal path.
inline bool localRemoveCurrentStablePet(LocalPetStable& stable,uint32_t petNumber,LocalPetSaveSlot mode) {
    if(!validLocalPetStable(stable))return false;
    if(mode!=LocalPetSaveSlot::Current&&mode!=LocalPetSaveSlot::Unslotted&&mode!=LocalPetSaveSlot::Deleted)return false;
    if(!stable.currentPet)return true;
    if(petNumber&&stable.currentPet->petNumber!=petNumber)return false;
    if(!petNumber&&mode!=LocalPetSaveSlot::Unslotted)return true;
    if(mode==LocalPetSaveSlot::Current)return true;
    auto staged=stable;
    if(mode==LocalPetSaveSlot::Unslotted)staged.unslottedPets.push_back(std::move(*staged.currentPet));
    staged.currentPet.reset();
    if(!validLocalPetStable(staged))return false;
    stable=std::move(staged);return true;
}
// Pet::LoadPetFromDB's selected-slot promotion: stable -> current is a swap;
// unslotted -> current first preserves the previous current in unslotted.
// Actor retirement/loading, DB Aura/Spell/CD rows and eligibility are callers'
// responsibilities. This only commits the complete durable metadata atomically.
inline bool localPromoteStablePetForLoad(LocalPetStable& stable,uint32_t petNumber) {
    if(!petNumber||!validLocalPetStable(stable))return false;
    const auto selected=localPetInfoForLoad(stable,0,petNumber,false);
    if(!selected.first)return false;
    if(selected.second==LocalPetSaveSlot::Current)return true;
    auto staged=stable;
    if(selected.second==LocalPetSaveSlot::Unslotted) {
        const auto it=std::find_if(staged.unslottedPets.begin(),staged.unslottedPets.end(),
            [&](const auto& pet){return pet.petNumber==petNumber;});
        auto loaded=std::move(*it);staged.unslottedPets.erase(it);
        if(staged.currentPet)staged.unslottedPets.push_back(std::move(*staged.currentPet));
        staged.currentPet=std::move(loaded);
    } else {
        const auto slot=unsigned(int(selected.second)-1);
        std::swap(staged.currentPet,staged.stabledPets[slot]);
    }
    if(!validLocalPetStable(staged))return false;
    stable=std::move(staged);return true;
}
}
