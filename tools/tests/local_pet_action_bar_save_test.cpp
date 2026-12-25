#include "game/local_pet_action_bar_save.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    auto bar=localDefaultPetActionBar();
    bar[3]=pet::packPetAction(pet::ActionType::Enabled,7800);
    bar[4]=pet::packPetAction(pet::ActionType::Disabled,42);
    bar[5]=(255u<<24)|0x00ffffffu;
    const auto data=localSavePetActionBar(bar);
    assert(data=="7 2 7 1 7 0 193 7800 129 42 255 16777215 1 0 6 2 6 1 6 0 ");
    auto restored=localDefaultPetActionBar();
    assert(localLoadPetActionBar(data,restored,[](uint32_t)->std::optional<bool>{return true;}));
    assert(restored==bar);
    std::cout<<"PASS source pet action-bar save text and loaded ten-slot roundtrip\n";
}
