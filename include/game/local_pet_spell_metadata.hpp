#pragma once
#include <cstdint>
#include <optional>

namespace wowee::game {
// Pinned AC4e80596 SpellInfo::IsAutocastable. This is a spell property,
// not pet spell knowledge, a user toggle, or executable effect admission.
inline bool localPetSpellIsAutocastable(uint32_t attributes,uint32_t attributesEx) {
    return !(attributes&0x00000040u)&&!(attributesEx&0x00020000u);
}
// Spell.dbc 12340 has 234 columns, Attributes at 4 and AttributesEx at 5.
// Reject a missing/mismatched record instead of interpreting absent bits as
// an autocastable spell. Caller owns the ID-to-record lookup.
template<class Table> std::optional<bool> localPetSpellAutocastMetadata(
    const Table& table,uint32_t row,uint32_t spellId) {
    if(!spellId||!table.isLoaded()||table.getFieldCount()!=234||
       row>=table.getRecordCount()||table.getUInt32(row,0)!=spellId)return std::nullopt;
    return localPetSpellIsAutocastable(table.getUInt32(row,4),table.getUInt32(row,5));
}
}
