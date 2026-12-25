#include "game/local_pet_action_bar_cleanup.hpp"
#include "game/local_pet_spell_book.hpp"
#include "game/local_pet_spell_persistence.hpp"
#include <cassert>
#include <iostream>
#include <vector>
using namespace wowee::game;
int main() {
    LocalPetSpellBook book;
    book.spells.emplace(42,LocalPetKnownSpell{pet::ActionType::Disabled,LocalPetSpellState::Unchanged});
    book.spells.emplace(43,LocalPetKnownSpell{pet::ActionType::Disabled,LocalPetSpellState::New});
    book.spells.emplace(44,LocalPetKnownSpell{pet::ActionType::Passive,LocalPetSpellState::Removed});
    assert(book.hasSpell(42)&&!book.hasSpell(44)&&!book.hasSpell(99));
    book.toggleAutocast(99,true,true);assert(book.autocast.empty());
    book.toggleAutocast(42,false,true);assert(book.autocast.empty());
    book.toggleAutocast(42,true,true);assert(book.spells.at(42).state==LocalPetSpellState::Changed);
    const auto once=book;book.toggleAutocast(42,true,true);assert(book==once);
    book.toggleAutocast(43,true,true);assert(book.spells.at(43).state==LocalPetSpellState::New);
    book.toggleAutocast(43,true,false);assert(book.spells.at(43).state==LocalPetSpellState::New);
    assert(book.spells.at(43).active==pet::ActionType::Disabled);
    book.toggleAutocast(42,true,false);assert(book.autocast.empty());
    auto knownBar=localDefaultPetActionBar();
    knownBar[3]=pet::packPetAction(pet::ActionType::Enabled,42);
    knownBar[4]=pet::packPetAction(pet::ActionType::Enabled,44);
    localCleanupPetActionBar(knownBar,[&](uint32_t id){return book.hasSpell(id);},
        [](uint32_t)->std::optional<bool>{return true;},
        [&](uint32_t id,bool enabled){book.toggleAutocast(id,true,enabled);});
    assert(book.autocast==std::vector<uint32_t>{42});
    assert(knownBar[4]==pet::packPetAction(pet::ActionType::Passive,0));
    book.spells.emplace(45,LocalPetKnownSpell{pet::ActionType::Passive,LocalPetSpellState::New,LocalPetSpellType::Family});
    book.spells.emplace(46,LocalPetKnownSpell{pet::ActionType::Passive,LocalPetSpellState::Removed,LocalPetSpellType::Family});
    book.spells.emplace(47,LocalPetKnownSpell{pet::ActionType::Disabled,LocalPetSpellState::Changed,LocalPetSpellType::Talent});
    const auto beforeSave=book;
    const auto saved=localPreparePetSpellSave(book);
    assert(book==beforeSave); // A failed outer transaction cannot dirty the live book.
    assert(saved.rows.size()==3&&saved.rows[0].id==42&&saved.rows[1].id==43&&saved.rows[2].id==47);
    assert(!saved.committedBook.spells.contains(44));
    assert(saved.committedBook.spells.at(42).state==LocalPetSpellState::Unchanged);
    assert(saved.committedBook.spells.at(43).state==LocalPetSpellState::Unchanged);
    assert(saved.committedBook.spells.at(45).state==LocalPetSpellState::New);
    assert(saved.committedBook.spells.at(46).state==LocalPetSpellState::Removed);
    assert(saved.committedBook.autocast==book.autocast);
    auto bar=localDefaultPetActionBar();
    bar[3]=pet::packPetAction(pet::ActionType::Enabled,42);
    bar[4]=pet::packPetAction(pet::ActionType::Disabled,43);
    bar[5]=pet::packPetAction(pet::ActionType::Passive,44);
    bar[6]=pet::packPetAction(pet::ActionType::Enabled,99);
    std::vector<std::pair<uint32_t,bool>> toggles;
    localCleanupPetActionBar(bar,[](uint32_t id){return id!=99;},
        [](uint32_t id){return id!=44;},
        [&](uint32_t id,bool enabled){toggles.emplace_back(id,enabled);});
    assert(toggles.size()==2);
    assert(toggles[0]==std::make_pair(42u,true));
    assert(toggles[1]==std::make_pair(43u,false));
    assert(bar[5]==pet::packPetAction(pet::ActionType::Passive,44));
    assert(bar[6]==pet::packPetAction(pet::ActionType::Passive,0));
    for(unsigned i:{0u,1u,2u,7u,8u,9u})assert(bar[i]==pet::defaultPetActionSlot(i));
    // SpellInfo existence and IsAutocastable are separate. optional(false)
    // still names a real SpellInfo; ToggleAutocast owns the early exclusion.
    bar=localDefaultPetActionBar();
    bar[3]=pet::packPetAction(pet::ActionType::Passive,43);
    bar[4]=42; // ACT_DECIDE is not an action-bar spell for this Source API.
    bar[5]=0xff00002au;
    unsigned knowledgeCalls=0,toggleCalls=0;
    localCleanupPetActionBar(bar,[&](uint32_t id){++knowledgeCalls;return id==43;},
        [](uint32_t)->std::optional<bool>{return false;},
        [&](uint32_t id,bool enabled){assert(id==43&&!enabled);++toggleCalls;});
    assert(knowledgeCalls==1&&toggleCalls==1);
    assert(bar[4]==42&&bar[5]==0xff00002au);
    std::cout<<"PASS Source cleanup separates pet knowledge, spell info and autocast toggle\n";
}
