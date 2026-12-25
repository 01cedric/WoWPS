#include "game/local_arena_enchant_import.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
using Db=wowee::pipeline::DBCFile;
using Rows=std::vector<std::vector<uint32_t>>;
static Db dbc(const Rows& rows) {
    assert(!rows.empty());std::vector<uint8_t> bytes{'W','D','B','C'};
    const auto put=[&](uint32_t n){for(unsigned b=0;b<4;++b)bytes.push_back(uint8_t(n>>(b*8)));};
    put(uint32_t(rows.size()));put(uint32_t(rows.front().size()));put(uint32_t(rows.front().size()*4));put(1);
    for(const auto& row:rows){assert(row.size()==rows.front().size());for(auto n:row)put(n);}
    bytes.push_back(0);Db table;assert(table.load(bytes));return table;
}
int main() {
    Rows rows(4,std::vector<uint32_t>(234));
    for(uint32_t n=0;n<rows.size();++n){rows[n][0]=90001+n;rows[n][6]=0x2000;rows[n][71]=54;rows[n][110]=100;}
    rows[0][6]=0;rows[1][110]=99;rows[1][72]=54;rows[1][111]=200;
    rows[2][110]=200; // Duplicate allowed enchant is canonicalized, not duplicated.
    auto spells=dbc(rows),enchants=dbc({{200},{100}});
    std::vector<uint32_t> result{777};std::string error;
    assert(importClientArenaAllowedEnchantments(&spells,&enchants,result,error));
    assert((result==std::vector<uint32_t>{100,200})&&error.empty());
    assert(spells.getUInt32(1,110)==99); // No source mutation.
    auto duplicate=rows;duplicate.back()[0]=duplicate.front()[0];auto bad=dbc(duplicate);
    assert(!importClientArenaAllowedEnchantments(&bad,&enchants,result,error));
    assert((result==std::vector<uint32_t>{100,200}));
    auto malformed=dbc({{1,2}});
    assert(!importClientArenaAllowedEnchantments(&malformed,&enchants,result,error));
    assert(!importClientArenaAllowedEnchantments(&spells,nullptr,result,error));
    auto duplicateEnchant=dbc({{100},{100}});
    assert(!importClientArenaAllowedEnchantments(&spells,&duplicateEnchant,result,error));
    // Existing pinned correction for spell67 clears MiscValue effect0.
    // An importer reading raw spell columns would incorrectly permit100 here.
    auto correctedRows=Rows{rows[3]};correctedRows[0][0]=67;
    auto corrected=dbc(correctedRows);
    assert(importClientArenaAllowedEnchantments(&corrected,&enchants,result,error));
    assert(result.empty()&&corrected.getUInt32(0,110)==100);
    std::cout<<"PASS binary DBC Arena enchant import scans all rows, first valid effect, sorted dedup, immutable source and atomic malformed/missing/duplicate refusal; synthetic data only\n";
}
