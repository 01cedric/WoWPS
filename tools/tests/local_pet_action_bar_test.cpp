#include "game/local_pet_action_bar.hpp"
#include "game/local_pet_spell_metadata.hpp"
#include <cassert>
#include <iostream>
#include <string>
using namespace wowee::game;
int main() {
    struct Table {
        bool loaded=true;uint32_t fields=234;
        std::array<std::array<uint32_t,6>,3> rows{{{{42,0,0,0,0,0}},{{43,0,0,0,0x40,0}},{{44,0,0,0,0,0x20000}}}};
        bool isLoaded()const{return loaded;}
        uint32_t getFieldCount()const{return fields;}
        uint32_t getRecordCount()const{return rows.size();}
        uint32_t getUInt32(uint32_t r,uint32_t c)const{return rows.at(r).at(c);}
    } table;
    assert(localPetSpellAutocastMetadata(table,0,42)==std::optional<bool>(true));
    assert(localPetSpellAutocastMetadata(table,1,43)==std::optional<bool>(false));
    assert(localPetSpellAutocastMetadata(table,2,44)==std::optional<bool>(false));
    assert(!localPetSpellAutocastMetadata(table,3,42));
    assert(!localPetSpellAutocastMetadata(table,0,43));
    assert(!localPetSpellAutocastMetadata(table,0,0));
    table.fields=216;assert(!localPetSpellAutocastMetadata(table,0,42));
    table.fields=234;table.loaded=false;assert(!localPetSpellAutocastMetadata(table,0,42));
    table.loaded=true;
    auto metadataLookup=[&](uint32_t id)->std::optional<bool> {
        for(uint32_t row=0;row<table.getRecordCount();++row)
            if(table.getUInt32(row,0)==id)return localPetSpellAutocastMetadata(table,row,id);
        return std::nullopt;
    };
    auto metadataBar=localDefaultPetActionBar();
    assert(localLoadPetActionBar("7 2 7 1 7 0 193 42 193 43 193 44 193 99 6 2 6 1 6 0",metadataBar,metadataLookup));
    assert(metadataBar[3]==pet::packPetAction(pet::ActionType::Enabled,42));
    assert(metadataBar[4]==pet::packPetAction(pet::ActionType::Passive,43));
    assert(metadataBar[5]==pet::packPetAction(pet::ActionType::Passive,44));
    assert(metadataBar[6]==pet::packPetAction(pet::ActionType::Passive,0));
    auto lookup=[](uint32_t id)->std::optional<bool> {
        if(id==42)return true;if(id==43)return false;return std::nullopt;
    };
    auto bar=localDefaultPetActionBar();const auto original=bar;
    assert(!localLoadPetActionBar("7 2",bar,lookup)&&bar==original);
    std::string text="7 2 7 1 7 0 193 42 193 43 129 99 1 42 6 2 6 1 6 0 ";
    assert(localLoadPetActionBar(text,bar,lookup));
    assert(bar[3]==pet::packPetAction(pet::ActionType::Enabled,42));
    assert(bar[4]==pet::packPetAction(pet::ActionType::Passive,43));
    assert(bar[5]==pet::packPetAction(pet::ActionType::Passive,0));
    assert(bar[6]==pet::packPetAction(pet::ActionType::Passive,42));
    const auto before=bar;
    assert(!localLoadPetActionBar(text+"1",bar,lookup)&&bar==before);
    assert(localLoadPetActionBar("256 1 7 +1 7 -1 193 42 193 43 129 99 1 42 6 2 6 1 6 0",bar,lookup));
    assert(bar[0]==before[0]&&bar[1]==before[1]&&bar[2]==before[2]);
    assert(localLoadPetActionBar("0 4294967295 7 1 7 0 193 42 193 43 129 99 1 42 6 2 6 1 6 0",bar,lookup));
    assert(bar[0]==0xffffffffu); // Source OR, not a masked 24-bit UI action.
    bar=original;
    assert(localLoadPetActionBar("  7  2 7 1 7 0 193 42 193 43 129 99 1 42 6 2 6 1 6 0  ",bar,lookup));
    assert(bar[0]==original[0]); // Empty space-delimited tokens are ignored.
    bar=original;
    assert(localLoadPetActionBar("7 4294967296 7 1x 7 0 193 42 193 43 129 99 1 42 6 2 6 1 6 0",bar,lookup));
    assert(bar[0]==original[0]&&bar[1]==original[1]);
    assert(bar[3]==pet::packPetAction(pet::ActionType::Enabled,42));
    unsigned lookups=0;
    auto counted=[&](uint32_t id)->std::optional<bool> {++lookups;return lookup(id);};
    assert(localLoadPetActionBar("7 42 6 42 0 42 255 42 193 42 129 42 1 42 6 2 6 1 6 0",bar,counted));
    assert(lookups==3); // Commands, reactions and other types do not query spells.
    assert(bar[2]==42&&bar[3]==0xff00002au);
    std::cout<<"PASS Source action-bar token count, per-slot numbers, lookup/autocast and unmasked OR\n";
}
