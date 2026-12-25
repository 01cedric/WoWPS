#include "game/local_pet_spell_learning.hpp"
#include "game/local_pet_action_bar_learning.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    LocalPetSpellBook book;
    struct Hooks {
        LocalPetSpellBook& book;std::vector<uint32_t> invalid,removed,effects;
        void invalidateSavedSpell(uint32_t id){invalid.push_back(id);}
        void removeSpell(uint32_t id,bool){removed.push_back(id);auto it=book.spells.find(id);assert(it!=book.spells.end());if(it->second.state==LocalPetSpellState::New)book.spells.erase(it);else it->second.state=LocalPetSpellState::Removed;}
        void passiveOrActionBar(uint32_t id,bool passive){effects.push_back(id*10+(passive?1:2));}
        void reconcileAuraState(uint32_t id){effects.push_back(id*10+3);}
        void addTalentCost(uint32_t id){effects.push_back(id*10+4);}
    } hooks{book};
    auto lookup=[](uint32_t id)->std::optional<LocalPetLearnSpellInfo> {
        if(id==42)return LocalPetLearnSpellInfo{true,false,42,1};
        if(id==43)return LocalPetLearnSpellInfo{true,false,42,2};
        if(id==44)return LocalPetLearnSpellInfo{false,true};
        if(id==45||id==46)return LocalPetLearnSpellInfo{true,false,0,0,{45,46}};
        if(id==47)return LocalPetLearnSpellInfo{true,false,42,1,{},true};
        return std::nullopt;
    };
    auto add=[&](uint32_t id,pet::ActionType active=pet::ActionType::Decide,LocalPetSpellState state=LocalPetSpellState::New){return localAddPetSpell(book,id,active,state,LocalPetSpellType::Normal,lookup,hooks);};
    assert(!add(99)&&hooks.invalid.empty());
    assert(!add(99,pet::ActionType::Disabled,LocalPetSpellState::Unchanged)&&hooks.invalid==std::vector<uint32_t>{99});
    assert(add(42)&&book.spells.at(42).active==pet::ActionType::Disabled);
    book.toggleAutocast(42,true,true);
    assert(add(43)&&!book.hasSpell(42)&&book.hasSpell(43));
    assert(book.spells.at(43).active==pet::ActionType::Enabled&&book.autocast==std::vector<uint32_t>{43});
    assert(!add(42));
    assert(!add(43,pet::ActionType::Disabled,LocalPetSpellState::Unchanged));
    assert(book.spells.at(43).state==LocalPetSpellState::Changed&&book.autocast.empty());
    assert(add(44)&&book.spells.at(44).active==pet::ActionType::Passive);
    assert(add(45)&&add(46)&&!book.hasSpell(45));
    book.spells.at(46).state=LocalPetSpellState::Removed;
    assert(add(46)&&book.spells.at(46).state==LocalPetSpellState::Changed);
    assert(hooks.effects[0]==422&&hooks.effects[1]==423&&hooks.effects[2]==424);
    assert(add(47)&&book.hasSpell(43)&&book.hasSpell(47)); // Talent position, missing TalentEntry: no ordinary rank fallback.
    auto bar=localDefaultPetActionBar();unsigned inserts=0;
    auto chain=[](uint32_t id){return id==42||id==43?42u:id;};
    auto inserted=[&](uint32_t){++inserts;};
    assert(localAddSpellToPetActionBar(bar,42,42,true,pet::ActionType::Decide,11,chain,inserted));
    assert(inserts==1&&bar[3]==pet::packPetAction(pet::ActionType::Disabled,42));
    bar[3]=pet::packPetAction(pet::ActionType::Enabled,42);
    assert(localAddSpellToPetActionBar(bar,43,42,true,pet::ActionType::Decide,11,chain,inserted));
    assert(inserts==1&&bar[3]==pet::packPetAction(pet::ActionType::Enabled,43));
    assert(!localAddSpellToPetActionBar(bar,44,44,false,pet::ActionType::Decide,10,chain,inserted));
    assert(localAddSpellToPetActionBar(bar,44,44,false,pet::ActionType::Decide,6,chain,inserted));
    assert(inserts==2&&bar[6]==pet::packPetAction(pet::ActionType::Passive,44));
    std::cout<<"PASS Source pet learning states, rank/autocast inheritance, talents and ordered hooks\n";
}
