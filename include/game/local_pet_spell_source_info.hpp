#pragma once
#include "game/local_pet_spell_metadata.hpp"
#include <array>
#include <algorithm>
#include <string>
#include <vector>
namespace wowee::game {
// Owned subset of Spell.dbc 12340, AC4e80596 DBCStructure::SpellEntry.
// Data only: rank chains/talents require their own source catalogs; this
// neither grants knowledge nor claims passive aura execution is implemented.
struct LocalPetSpellSourceInfo {
    uint32_t id=0;
    std::array<uint32_t,8> attributes{};
    uint32_t casterAuraState=0,casterAuraStateNot=0;
    uint32_t casterAuraSpell=0,excludeCasterAuraSpell=0,spellLevel=0;
    bool passive()const{return attributes[0]&0x40u;}
    bool autocastable()const{return localPetSpellIsAutocastable(attributes[0],attributes[1]);}
    bool operator==(const LocalPetSpellSourceInfo&)const=default;
};
inline bool validLocalPetSpellSourceCatalog(const std::vector<LocalPetSpellSourceInfo>& rows) {
    uint32_t previous=0;
    for(const auto& row:rows){if(!row.id||row.id<=previous)return false;previous=row.id;}
    return true;
}
inline const LocalPetSpellSourceInfo* localFindPetSpellSourceInfo(
    const std::vector<LocalPetSpellSourceInfo>& rows,uint32_t id) {
    const auto it=std::lower_bound(rows.begin(),rows.end(),id,
        [](const auto& row,uint32_t value){return row.id<value;});
    return it!=rows.end()&&it->id==id?&*it:nullptr;
}
template<class Table> std::optional<LocalPetSpellSourceInfo> localPetSpellSourceInfo(
    const Table& table,uint32_t row,uint32_t id) {
    if(!localPetSpellAutocastMetadata(table,row,id))return std::nullopt;
    LocalPetSpellSourceInfo info;info.id=id;
    for(unsigned i=0;i<info.attributes.size();++i)info.attributes[i]=table.getUInt32(row,4+i);
    info.casterAuraState=table.getUInt32(row,20);info.casterAuraStateNot=table.getUInt32(row,22);
    info.casterAuraSpell=table.getUInt32(row,24);info.excludeCasterAuraSpell=table.getUInt32(row,26);
    info.spellLevel=table.getUInt32(row,39);return info;
}
template<class Table> bool localImportPetSpellSourceInfo(const Table& table,
    std::vector<LocalPetSpellSourceInfo>& destination,std::string& error) {
    if(!table.isLoaded()||table.getFieldCount()!=234) {
        error="Pet spell source metadata requires loaded Spell.dbc 12340 (234 fields)";return false;
    }
    std::vector<LocalPetSpellSourceInfo> staged;
    staged.reserve(table.getRecordCount());
    for(uint32_t row=0;row<table.getRecordCount();++row) {
        const auto id=table.getUInt32(row,0);if(!id)continue;
        const auto info=localPetSpellSourceInfo(table,row,id);
        if(!info){error="Invalid pet spell source record";return false;}
        staged.push_back(*info);
    }
    std::sort(staged.begin(),staged.end(),[](const auto& a,const auto& b){return a.id<b.id;});
    for(size_t i=1;i<staged.size();++i)if(staged[i-1].id==staged[i].id) {
        error="Duplicate pet spell source ID";return false;
    }
    destination=std::move(staged);error.clear();return true;
}
}
