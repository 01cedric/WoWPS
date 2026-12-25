#pragma once
#include "game/local_pet_action_bar.hpp"
namespace wowee::game {
// CharmInfo::AddSpellToActionBar, non-null learned SpellInfo path.
// FirstRank must implement SpellMgr::GetFirstSpellInChain. Inserted owns
// the guarded charmer-player 500ms cooldown announcement, if applicable.
template<class FirstRank,class Inserted> bool localAddSpellToPetActionBar(
    LocalPetActionBar& bar,uint32_t id,uint32_t firstRank,bool autocastable,
    pet::ActionType state,uint32_t index,FirstRank first,Inserted inserted) {
    auto spellType=[](uint32_t packed){const auto type=packed>>24;return type==1||type==129||type==193;};
    for(auto& packed:bar) {
        const auto action=pet::petActionId(packed);
        if(action&&spellType(packed)&&first(action)==firstRank) {
            packed=(packed&0xff000000u)|id;return true;
        }
    }
    for(unsigned i=0;i<bar.size();++i)if(!pet::petActionId(bar[i])&&spellType(bar[i])) {
        if(i!=index&&index<=bar.size())continue;
        const auto type=state==pet::ActionType::Decide?
            (autocastable?pet::ActionType::Disabled:pet::ActionType::Passive):state;
        bar[i]=id|(uint32_t(type)<<24);inserted(id);return true;
    }
    return false;
}
}
