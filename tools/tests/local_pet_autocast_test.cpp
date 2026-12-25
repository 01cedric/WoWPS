#include "game/local_pet_autocast.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    LocalPetSpellBook book;
    auto bar=localDefaultPetActionBar();
    bar[3]=pet::packPetAction(pet::ActionType::Disabled,7800);
    bar[4]=bar[3];
    const auto original=bar;
    assert(!localSetLearnedPetAutocast(book,bar,7800,true,true));
    assert(bar==original&&book.spells.empty());
    book.spells[7800]={pet::ActionType::Disabled,LocalPetSpellState::Unchanged,LocalPetSpellType::Normal};
    assert(!localSetLearnedPetAutocast(book,bar,7800,false,true));
    assert(bar==original&&book.autocast.empty());
    assert(localSetLearnedPetAutocast(book,bar,7800,true,true));
    assert(book.autocast==std::vector<uint32_t>{7800});
    assert(book.spells.at(7800).state==LocalPetSpellState::Changed);
    assert(bar[3]==pet::packPetAction(pet::ActionType::Enabled,7800));
    assert(bar[4]==original[4]); // Source changes first matching spell button only.
    assert(localSetLearnedPetAutocast(book,bar,7800,true,true));
    assert(book.autocast.size()==1);
    assert(localSetLearnedPetAutocast(book,bar,7800,true,false));
    assert(book.autocast.empty()&&bar==original);
    book.spells.at(7800).state=LocalPetSpellState::Removed;
    assert(!localSetLearnedPetAutocast(book,bar,7800,true,true));
    assert(bar==original);
    std::cout<<"PASS learned pet autocast knowledge/metadata gates, book state and first matching bar synchronization\n";
}
