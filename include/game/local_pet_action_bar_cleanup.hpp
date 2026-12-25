#pragma once
#include "game/local_pet_action_bar.hpp"
namespace wowee::game {
// AC4e80596 Pet::CleanupActionBar, after actual pet spell knowledge load.
// Lookup is source spell-info availability; HasSpell is pet knowledge.
// Toggle must implement Pet::ToggleAutocast (including its own exclusions).
template<class HasSpell,class Lookup,class Toggle>
void localCleanupPetActionBar(LocalPetActionBar& bar,HasSpell hasSpell,
    Lookup lookup,Toggle toggle) {
    for(auto& packed:bar) {
        const auto action=pet::petActionId(packed);
        const auto type=packed>>24;
        if(!action||(type!=1&&type!=129&&type!=193))continue;
        if(!hasSpell(action))packed=pet::packPetAction(pet::ActionType::Passive,0);
        else if(lookup(action))toggle(action,type==193);
    }
}
}
