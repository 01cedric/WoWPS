#include "game/local_pet_spell_load.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    LocalPetSpellBook book;
    struct Hooks {
        unsigned invalid=0,bar=0,aura=0,talent=0;
        void invalidateSavedSpell(uint32_t id){assert(id==99);++invalid;}
        void removeSpell(uint32_t,bool){assert(false);}
        void passiveOrActionBar(uint32_t,bool passive){assert(!passive);++bar;}
        void reconcileAuraState(uint32_t){++aura;}
        void addTalentCost(uint32_t){++talent;}
    } hooks;
    auto lookup=[](uint32_t id)->std::optional<LocalPetLearnSpellInfo>{
        if(id==42)return LocalPetLearnSpellInfo{true,false,42,1};
        if(id==43)return LocalPetLearnSpellInfo{false,false,43,1};
        return std::nullopt;
    };
    localLoadPetSpells(book,{{42,pet::ActionType::Enabled},{43,pet::ActionType::Decide},{99,pet::ActionType::Enabled}},lookup,hooks);
    assert(hooks.invalid==1&&hooks.bar==2&&hooks.aura==2&&hooks.talent==2);
    assert(book.hasSpell(42)&&book.hasSpell(43)&&!book.hasSpell(99));
    assert(book.spells.at(42).state==LocalPetSpellState::Unchanged);
    assert(book.spells.at(43).active==pet::ActionType::Passive);
    assert(book.autocast==std::vector<uint32_t>{42});
    std::cout<<"PASS source durable rows enter common learned-spell path and invalid cleanup hook\n";
}
