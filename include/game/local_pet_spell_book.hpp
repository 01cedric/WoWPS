#pragma once
#include "game/pet_action.hpp"
#include <algorithm>
#include <unordered_map>
#include <vector>
namespace wowee::game {
// AC4e80596 PetDefines.h / Pet::HasSpell / Pet::ToggleAutocast.
// State container only: never derives knowledge from action-bar buttons.
enum class LocalPetSpellState:uint8_t { Unchanged=0,Changed=1,New=2,Removed=3 };
enum class LocalPetSpellType:uint8_t { Normal=0,Family=1,Talent=2 };
struct LocalPetKnownSpell {
    pet::ActionType active=pet::ActionType::Passive;
    LocalPetSpellState state=LocalPetSpellState::Unchanged;
    LocalPetSpellType type=LocalPetSpellType::Normal;
    bool operator==(const LocalPetKnownSpell&)const=default;
};
struct LocalPetSpellBook {
    std::unordered_map<uint32_t,LocalPetKnownSpell> spells;
    std::vector<uint32_t> autocast;
    bool hasSpell(uint32_t id)const {
        const auto it=spells.find(id);
        return it!=spells.end()&&it->second.state!=LocalPetSpellState::Removed;
    }
    void toggleAutocast(uint32_t id,bool isAutocastable,bool apply) {
        if(!isAutocastable)return;
        const auto it=spells.find(id);if(it==spells.end())return;
        const auto autoIt=std::find(autocast.begin(),autocast.end(),id);
        if(apply) {
            if(autoIt!=autocast.end())return;
            autocast.push_back(id);
            if(it->second.active!=pet::ActionType::Enabled) {
                it->second.active=pet::ActionType::Enabled;
                if(it->second.state!=LocalPetSpellState::New)it->second.state=LocalPetSpellState::Changed;
            }
        } else {
            if(autoIt==autocast.end())return;
            autocast.erase(autoIt);
            if(it->second.active!=pet::ActionType::Disabled) {
                it->second.active=pet::ActionType::Disabled;
                if(it->second.state!=LocalPetSpellState::New)it->second.state=LocalPetSpellState::Changed;
            }
        }
    }
    bool operator==(const LocalPetSpellBook&)const=default;
};
}
