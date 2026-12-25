#pragma once
#include "game/local_pet_action_bar.hpp"
#include "game/local_pet_spell_book.hpp"
namespace wowee::game {
// AC4e80596 PetHandler::HandlePetSpellAutocastOpcode and
// CharmInfo::SetSpellAutocast. Caller owns actor/owner authentication.
inline bool localSetLearnedPetAutocast(LocalPetSpellBook& book,
    LocalPetActionBar& bar,uint32_t id,bool autocastable,bool enabled) {
    if(!book.hasSpell(id)||!autocastable)return false;
    book.toggleAutocast(id,true,enabled);
    for(auto& button:bar) {
        const auto type=button>>24;
        if((button&0x00ffffffu)==id&&(type==1||type==129||type==193)) {
            button=pet::packPetAction(enabled?pet::ActionType::Enabled:pet::ActionType::Disabled,id);
            break;
        }
    }
    return true;
}
}
