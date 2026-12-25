// Authored DBC fixtures exercise the real glyph importer, not an original-DBC census.
#include "game/local_glyph_import.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace wowee::game;
using wowee::pipeline::DBCFile;
namespace {
DBCFile table(const std::vector<std::vector<uint32_t>>& rows,std::string strings=std::string(1,'\0')) {
    assert(!rows.empty());std::vector<uint8_t> bytes{'W','D','B','C'};
    const auto u32=[&](uint32_t v){for(unsigned i=0;i<4;++i)bytes.push_back(uint8_t(v>>(8*i)));};
    u32(uint32_t(rows.size()));u32(uint32_t(rows[0].size()));u32(uint32_t(rows[0].size()*4));u32(uint32_t(strings.size()));
    for(const auto& row:rows){assert(row.size()==rows[0].size());for(auto v:row)u32(v);}
    bytes.insert(bytes.end(),strings.begin(),strings.end());DBCFile out;assert(out.load(bytes));return out;
}
std::vector<uint32_t> auraRow(){
    std::vector<uint32_t> row(234);row[0]=63334;row[4]=64;row[39]=1;row[68]=UINT32_MAX;
    row[71]=6;row[74]=1;row[86]=1;row[95]=4;row[136]=1;row[225]=32;return row;
}
LocalSpellImport imported(const std::vector<uint32_t>& aura,uint32_t missing=0){
    std::vector<uint32_t> use(234);use[0]=63959;use[4]=0x10000000;use[28]=2;use[71]=74;use[86]=1;use[110]=772;use[136]=1;
    const std::string names("\0Glyph of Disease\0",18);
    auto spells=table({aura,use},names);std::vector<uint32_t> range(40);range[0]=1;
    auto ranges=table({range}),casts=table({{1,0,0,0},{2,5000,0,0}}),durations=table({{1,UINT32_MAX,0,UINT32_MAX}});
    auto properties=table({{772,63334,0,0}});
    auto slots=table({{21,0,1},{22,1,2},{23,1,3},{24,0,4},{25,1,5},{26,0,6}});
    LocalSpellImport out;
    for(auto id:{50842u,55078u,55095u})if(id!=missing){
        LocalSpellDefinition s;s.id=id;s.allowableClasses=32;s.clientSpell=true;
        if(id==50842)s.pestilenceProfile=true;else{s.periodicDamage=10;s.periodicIntervalMs=3000;s.durationMs=15000;}
        out.spells.push_back(s);
    }
    importClientGlyphs(out,&properties,&slots,&spells,&ranges,&casts,&durations,nullptr,nullptr);
    return out;
}
const LocalGlyphItem& item(const LocalSpellImport& out){
    for(const auto& i:out.glyphContent.items)if(i.itemId==45805)return i;std::abort();
}
}
int main(){
    const auto base=auraRow();auto good=imported(base);
    assert(item(good).unsupportedReason.empty()&&item(good).glyphId==772&&item(good).classId==6);
    bool found=false;
    for(const auto& s:good.spells)if(s.id==63334){found=true;assert(s.passive&&s.glyphDiseaseRefresh&&s.glyphId==772&&s.allowableClasses==32&&
        s.unsupportedReason.empty()&&!s.glyphDummyAmount&&!s.damage&&!s.buffStats[0]);}
    assert(found&&good.glyphContent.socketsReady);
    for(auto missing:{50842u,55078u,55095u})assert(!item(imported(base,missing)).unsupportedReason.empty());
    // Additional effects, wrong targets/aura, proc behavior, costs, form and
    // scaling restrictions must not disappear when constructing a marker.
    const std::pair<unsigned,uint32_t> mutations[]={
        {4,0},{71,3},{72,6},{73,6},{74,2},{86,6},{89,1},{95,42},{98,1000},{113,1},{116,55078},
        {34,1},{36,1},{41,6},{42,10},{43,1},{44,1},{45,1},{204,1},{226,1},{29,1},{30,1},{12,1},{14,1},{52,1},{60,1},{77,1}};
    for(auto [column,value]:mutations){auto bad=base;bad[column]=value;assert(!item(imported(bad)).unsupportedReason.empty());}
    // ProcChance alone has no effect without ProcFlags; the amount and (4.410) the
    // dummy aura's MiscValue (14 in the client data) are read by nothing.
    auto inert=base;inert[35]=100;inert[80]=123;inert[110]=14;assert(item(imported(inert)).unsupportedReason.empty());
    std::cout<<"PASS disease glyph import: real socket/item pipeline, reviewed marker, missing dependencies and malformed profile rejection\n";
}
