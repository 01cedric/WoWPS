#include "game/local_pet_action_bar.hpp"
#include "game/local_pet_spell_metadata.hpp"
#include "game/local_pet_spell_source_info.hpp"
#include "pipeline/dbc_loader.hpp"
#include <cassert>
#include <iostream>
#include <vector>
using namespace wowee::game;
int main() {
    // Authored WDBC bytes, decoded by the actual production DBCFile loader.
    // Not an original client-data acceptance certificate.
    std::vector<uint8_t> bytes(20+3*234*4+1);
    auto word=[&](size_t offset,uint32_t value) {
        for(unsigned n=0;n<4;++n)bytes.at(offset+n)=uint8_t(value>>(8*n));
    };
    bytes[0]='W';bytes[1]='D';bytes[2]='B';bytes[3]='C';
    word(4,3);word(8,234);word(12,234*4);word(16,1);
    for(unsigned row=0;row<3;++row)word(20+row*234*4,42+row);
    word(20+234*4+4*4,0x40);
    word(20+2*234*4+5*4,0x20000);
    for(unsigned i=2;i<8;++i)word(20+(4+i)*4,0x12345670u+i);
    word(20+20*4,17);word(20+22*4,12);
    word(20+24*4,0xf1234567u);word(20+26*4,0xe1234567u);word(20+39*4,80);
    wowee::pipeline::DBCFile table;
    assert(table.load(bytes));
    assert(localPetSpellAutocastMetadata(table,0,42)==std::optional<bool>(true));
    assert(localPetSpellAutocastMetadata(table,1,43)==std::optional<bool>(false));
    assert(localPetSpellAutocastMetadata(table,2,44)==std::optional<bool>(false));
    auto lookup=[&](uint32_t id)->std::optional<bool> {
        for(uint32_t row=0;row<table.getRecordCount();++row)
            if(table.getUInt32(row,0)==id)return localPetSpellAutocastMetadata(table,row,id);
        return std::nullopt;
    };
    auto bar=localDefaultPetActionBar();
    assert(localLoadPetActionBar("7 2 7 1 7 0 193 42 193 43 193 44 193 99 6 2 6 1 6 0",bar,lookup));
    assert(bar[3]==pet::packPetAction(pet::ActionType::Enabled,42));
    assert(bar[4]==pet::packPetAction(pet::ActionType::Passive,43));
    assert(bar[5]==pet::packPetAction(pet::ActionType::Passive,44));
    assert(bar[6]==pet::packPetAction(pet::ActionType::Passive,0));
    const auto source=localPetSpellSourceInfo(table,0,42);assert(source);
    std::vector<LocalPetSpellSourceInfo> catalog;std::string error;
    assert(localImportPetSpellSourceInfo(table,catalog,error)&&catalog.size()==3);
    assert(catalog[0].id==42&&catalog[1].id==43&&catalog[2].id==44);
    assert(validLocalPetSpellSourceCatalog(catalog));
    assert(localFindPetSpellSourceInfo(catalog,43)->passive());
    assert(!localFindPetSpellSourceInfo(catalog,99)&&!localFindPetSpellSourceInfo(catalog,0));
    auto malformed=catalog;malformed[1].id=42;assert(!validLocalPetSpellSourceCatalog(malformed));
    malformed=catalog;malformed[0].id=0;assert(!validLocalPetSpellSourceCatalog(malformed));
    malformed=catalog;std::swap(malformed[0],malformed[1]);assert(!validLocalPetSpellSourceCatalog(malformed));
    assert(source->attributes[7]==0x12345677u&&source->casterAuraState==17&&source->casterAuraStateNot==12);
    assert(source->casterAuraSpell==0xf1234567u&&source->excludeCasterAuraSpell==0xe1234567u&&source->spellLevel==80);
    assert(!source->passive()&&source->autocastable());
    const auto passive=localPetSpellSourceInfo(table,1,43);
    const auto noAuto=localPetSpellSourceInfo(table,2,44);
    assert(passive&&passive->passive()&&!passive->autocastable());
    assert(noAuto&&!noAuto->passive()&&!noAuto->autocastable());
    table=wowee::pipeline::DBCFile{};
    assert(!table.isLoaded()&&source->casterAuraSpell==0xf1234567u);
    const auto preserved=catalog;
    assert(!localImportPetSpellSourceInfo(table,catalog,error)&&catalog==preserved&&!error.empty());
    word(20+234*4,42);assert(table.load(bytes));
    assert(!localImportPetSpellSourceInfo(table,catalog,error)&&catalog==preserved);
    std::cout<<"PASS production WDBC loader -> pet metadata -> action bar (authored bytes)\n";
}
