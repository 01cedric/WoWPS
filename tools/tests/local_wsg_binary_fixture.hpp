#pragma once
#include "game/local_wsg_spell_import.hpp"
#include <cassert>
#include <cstring>
#include <memory>
// Binary synthetic234/4/2 rows, not Original-DBC acceptance.
namespace wsg_import_fixture {
using Db=wowee::pipeline::DBCFile;
using Rows=std::vector<std::vector<uint32_t>>;
inline std::unique_ptr<Db> dbc(const Rows& rows,const std::string& strings=std::string(1,'\0')) {
    assert(!rows.empty());std::vector<uint8_t> bytes{'W','D','B','C'};
    const auto put=[&](uint32_t value){for(unsigned n=0;n<4;++n)bytes.push_back(uint8_t(value>>(8*n)));};
    put(uint32_t(rows.size()));put(uint32_t(rows.front().size()));put(uint32_t(rows.front().size()*4));put(uint32_t(strings.size()));
    for(const auto& row:rows){assert(row.size()==rows.front().size());for(auto value:row)put(value);}
    bytes.insert(bytes.end(),strings.begin(),strings.end());auto db=std::make_unique<Db>();assert(db->load(bytes));return db;
}
struct Fixture {
    Rows spells,durations={{1,UINT32_MAX,0,UINT32_MAX},{2,3000,0,3000}},icons={{1,1}};
    std::string names=std::string("\0Synthetic WSG\0",15),paths=std::string("\0Interface\\Icons\\Synthetic\0",27);
    Fixture() {
        for(uint32_t id:{23333u,23335u,42792u,46392u,46393u}) {
            std::vector<uint32_t> row(234);row[0]=id;row[40]=id==42792?2:1;
            row[133]=1;row[136]=1;row[71]=6;row[86]=1;row[95]=4;row[74]=1;row[32]=1;
            if(id==46392||id==46393){row[95]=87;row[80]=9;row[110]=127;row[4]=0x04000000u;}
            spells.push_back(std::move(row));
        }
    }
    auto read()const {
        auto spell=dbc(spells,names),duration=dbc(durations),icon=dbc(icons,paths);
        return wowee::game::importClientWsgSpellMetadata(spell.get(),duration.get(),icon.get());
    }
};
}
