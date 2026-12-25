#pragma once
#include "game/local_pet_action_bar.hpp"
#include <string>
namespace wowee::game {
// AC4e80596 Pet::GenerateActionBarData: all ten Type/Action pairs,
// including commands/reactions and a trailing space. No knowledge inference.
inline std::string localSavePetActionBar(const LocalPetActionBar& bar) {
    std::string data;
    for(const auto button:bar) {
        data+=std::to_string(button>>24);data+=' ';
        data+=std::to_string(button&0x00ffffffu);data+=' ';
    }
    return data;
}
}
