#include "game/local_arena_enchant_policy.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
int main() {
    const auto exists=[](uint32_t id){return id==100||id==200;};
    assert(localArenaAllowedEnchantFromSource(0,{54,0,0},{100,0,0},exists)==0);
    assert(localArenaAllowedEnchantFromSource(0x2000,{53,0,0},{100,0,0},exists)==0);
    assert(localArenaAllowedEnchantFromSource(0x2000,{54,54,54},{99,100,200},exists)==100);
    assert(localArenaAllowedEnchantFromSource(0x2000,{54,54,54},{100,200,99},exists)==100);
    assert(localArenaAllowedEnchantFromSource(0x2000,{54,54,54},{-1,0,200},exists)==200);
    assert(localArenaAllowedEnchantFromSource(0x2000,{54,54,54},{-1,0,99},exists)==0);
    assert(localArenaAllowedEnchantFromSource(0xffffffff,{0,0,54},{0,0,200},exists)==200);
    std::cout<<"PASS Original Arena enchant attribute/effect/valid-row selection; no DBC importer or inventory cleanup proof\n";
}
