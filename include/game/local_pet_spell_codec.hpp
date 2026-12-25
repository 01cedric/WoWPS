#pragma once
#include "game/local_pet_spell_persistence.hpp"
#include <unordered_set>
namespace wowee::game {
// Separate private pet_spell rows; never add these to generic LAN actors.
inline bool validLocalPetSavedSpells(const std::vector<LocalPetSavedSpell>& rows) {
    if(rows.size()>65535)return false;
    std::unordered_set<uint32_t> ids;
    for(const auto& row:rows)if(!row.id||!ids.insert(row.id).second)return false;
    return true;
}
template<class Writer> bool writeLocalPetSavedSpells(Writer& w,const std::vector<LocalPetSavedSpell>& rows) {
    if(!validLocalPetSavedSpells(rows))return false;
    w.u16(uint16_t(rows.size()));
    for(const auto& row:rows){w.u32(row.id);w.u8(uint8_t(row.active));}
    return true;
}
template<class Reader> bool readLocalPetSavedSpells(Reader& r,std::vector<LocalPetSavedSpell>& out) {
    const auto count=r.u16();
    if(!r.valid||r.offset>r.size||count>(r.size-r.offset)/5)return false;
    std::vector<LocalPetSavedSpell> rows;rows.reserve(count);
    for(unsigned i=0;i<count;++i){LocalPetSavedSpell row;row.id=r.u32();row.active=pet::ActionType(r.u8());rows.push_back(row);}
    if(!r.valid||!validLocalPetSavedSpells(rows))return false;
    out=std::move(rows);return true;
}
}
