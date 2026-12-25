#pragma once
#include "game/local_pet_spell_learning.hpp"
#include "game/local_pet_spell_persistence.hpp"
namespace wowee::game {
// AC4e80596 Pet::_LoadSpells: each durable row enters the common addSpell
// path as UNCHANGED/NORMAL, including invalid-row cleanup through Hooks.
// Callers must supply actual metadata and transactional world/DB hooks.
template<class Lookup,class Hooks>
void localLoadPetSpells(LocalPetSpellBook& book,
    const std::vector<LocalPetSavedSpell>& rows,Lookup lookup,Hooks& hooks) {
    for(const auto& row:rows)
        localAddPetSpell(book,row.id,row.active,LocalPetSpellState::Unchanged,
            LocalPetSpellType::Normal,lookup,hooks);
}
}
