#include "game/local_pvp_spell_rules.hpp"
#include "game/local_spell_import.hpp"
#include <cassert>
#include <iostream>
using namespace wowee::game;
using wowee::pipeline::DBCFile;
static DBCFile table(const std::vector<std::vector<uint32_t>>& rows){
    std::vector<uint8_t> bytes{'W','D','B','C'};const auto put=[&](uint32_t v){for(unsigned i=0;i<4;++i)bytes.push_back(uint8_t(v>>(8*i)));};
    put(uint32_t(rows.size()));put(uint32_t(rows.front().size()));put(uint32_t(rows.front().size()*4));put(1);
    for(const auto& row:rows){assert(row.size()==rows.front().size());for(auto v:row)put(v);}bytes.push_back(0);DBCFile result;assert(result.load(bytes));return result;
}
int main(){
    LocalSpellDefinition d;d.sourceRecoveryTimeMs=599999;assert(!localPvpSpellRefusal(d,4,true));
    d.sourceRecoveryTimeMs=600000;d.cooldownMs=0;assert(localPvpSpellRefusal(d,4,true));assert(!localPvpSpellRefusal(d,3,true));
    d.sourceIgnoreArenaRestrictions=true;assert(!localPvpSpellRefusal(d,4,true));
    d.sourceNotInArena=true;assert(localPvpSpellRefusal(d,4,true));assert(!localPvpSpellRefusal(d,0,false));
    d.sourceOnlyBattlegrounds=true;assert(localPvpSpellRefusal(d,3,false));assert(!localPvpSpellRefusal(d,3,true));
    d={};d.sourceCategoryRecoveryTimeMs=600000;d.categoryCooldownMs=0;
    assert(localPvpSpellRefusal(d,4,true));assert(!localPvpSpellRefusal(d,3,true));
    d.sourceIgnoreArenaRestrictions=true;assert(!localPvpSpellRefusal(d,4,true));
    std::vector<uint32_t> row(234);row[0]=900200;row[28]=1;row[39]=row[40]=1;row[41]=5;row[46]=1;row[68]=UINT32_MAX;
    row[71]=146;row[74]=1;row[86]=1;row[208]=15;row[225]=32;row[7]=0x800;row[8]=0x30000;row[29]=599999;row[30]=600000;
    auto spells=table({row});std::vector<uint32_t> range(40);range[0]=1;
    auto ranges=table({range}),casts=table({{1,0,0,0}}),durations=table({{1,20000,0,20000}});
    detail::ClientSpellTables t;t.spells=&spells;t.ranges=&ranges;t.casts=&casts;t.durations=&durations;
    t.spellIndex={{row[0],0}};t.rangeIndex={{1,0}};t.castIndex={{1,0}};t.durationIndex={{1,0}};
    LocalSpellDefinition imported;imported.id=row[0];imported.clientSpell=true;detail::decodeClientSpell(t,0,imported);
    assert(imported.sourceOnlyBattlegrounds&&imported.sourceNotInArena&&imported.sourceIgnoreArenaRestrictions&&
           imported.sourceRecoveryTimeMs==599999&&imported.sourceCategoryRecoveryTimeMs==600000);
    std::cout<<"PASS actual authored-row importer metadata and pure PvP spell gates:600000ms boundary, explicit prohibition overrides exception, actual membership required; not original DBC coverage\n";
}
