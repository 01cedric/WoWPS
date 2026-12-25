#include "game/local_pet_spell_source_info.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
struct Table {
    std::array<uint32_t,234> cells{};bool loaded=true;uint32_t fields=234;
    bool isLoaded()const{return loaded;}
    uint32_t getFieldCount()const{return fields;}
    uint32_t getRecordCount()const{return 1;}
    uint32_t getUInt32(uint32_t row,uint32_t field)const{assert(row==0);return cells.at(field);}
};
int main() {
    Table table;table.cells[0]=42;
    for(unsigned i=0;i<8;++i)table.cells[4+i]=0x10000000u+i;
    table.cells[20]=17;table.cells[22]=12;table.cells[24]=123;table.cells[26]=456;table.cells[39]=80;
    auto info=localPetSpellSourceInfo(table,0,42);assert(info);
    assert(info->casterAuraState==17&&info->casterAuraStateNot==12);
    assert(info->casterAuraSpell==123&&info->excludeCasterAuraSpell==456&&info->spellLevel==80);
    assert(info->attributes[7]==0x10000007u&&!info->passive()&&info->autocastable());
    table.cells[4]|=0x40u;info=localPetSpellSourceInfo(table,0,42);
    assert(info&&info->passive()&&!info->autocastable());
    table.cells[4]&=~0x40u;table.cells[5]|=0x20000u;info=localPetSpellSourceInfo(table,0,42);
    assert(info&&!info->passive()&&!info->autocastable());
    assert(!localPetSpellSourceInfo(table,1,42)&&!localPetSpellSourceInfo(table,0,43));
    table.fields=233;assert(!localPetSpellSourceInfo(table,0,42));
    table.fields=234;table.loaded=false;assert(!localPetSpellSourceInfo(table,0,42));
    std::cout<<"PASS source pet spell attributes/passive/autocast/aura-state prerequisites, structural table refusal\n";
}
