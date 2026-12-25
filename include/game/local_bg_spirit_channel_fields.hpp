#pragma once
#include "game/entity.hpp"
#include "game/update_field_table.hpp"

namespace wowee::game {
// Pinned WotLK AddSpiritGuide unit fields; no hard-coded wire indices and no
// fabricated mapping for another expansion. Never dispatch a gameplay cast.
inline void setLocalBgSpiritChannelFields(Unit& unit,uint64_t guid,bool active) {
    const auto set=[&](UF field,uint32_t value) {
        const auto index=fieldIndex(field);if(index!=0xffff)unit.setField(index,value);
    };
    set(UF::UNIT_FIELD_CHANNEL_OBJECT_LO,active?uint32_t(guid):0);
    set(UF::UNIT_FIELD_CHANNEL_OBJECT_HI,active?uint32_t(guid>>32):0);
    set(UF::UNIT_CHANNEL_SPELL,active?22011u:0u);
    set(UF::UNIT_MOD_CAST_SPEED,0x3f800000u); // float 1.0, as the source guide factory.
}
}
