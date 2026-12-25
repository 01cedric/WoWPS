#pragma once
#include "game/local_pet_spell_book.hpp"
namespace wowee::game {
struct LocalPetSavedSpell {
    uint32_t id=0;
    pet::ActionType active=pet::ActionType::Passive;
    bool operator==(const LocalPetSavedSpell&)const=default;
};
struct LocalPetSpellSave {
    std::vector<LocalPetSavedSpell> rows;
    LocalPetSpellBook committedBook;
};
// AC4e80596 Pet::_SaveSpells replaces all durable rows for the PetNumber.
// Prepare on a copy: callers must publish committedBook only after their
// durable transaction succeeds. FAMILY is skipped before REMOVED handling.
inline LocalPetSpellSave localPreparePetSpellSave(const LocalPetSpellBook& book) {
    LocalPetSpellSave save;save.committedBook=book;
    auto& spells=save.committedBook.spells;
    for(auto it=spells.begin();it!=spells.end();) {
        if(it->second.type==LocalPetSpellType::Family){++it;continue;}
        if(it->second.state==LocalPetSpellState::Removed){it=spells.erase(it);continue;}
        save.rows.push_back({it->first,it->second.active});
        it->second.state=LocalPetSpellState::Unchanged;++it;
    }
    std::sort(save.rows.begin(),save.rows.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    return save;
}
}
