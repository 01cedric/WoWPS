#pragma once
#include <array>
#include <cassert>
#include <vector>

// Include after the real local_realm.cpp codec. Walk its named subcodecs,
// validate the complete current layout, then corrupt the intended field.
// Tail-relative magic offsets silently targeted other fields after LAN changes.
namespace wowee::game {
struct LocalNetworkVitalsTestOffsets {
    size_t ghost=0,corpseValid=0,stand=0,runeTypes=0,phase=0,combat=0;
    std::array<size_t,6> runeTimers{};
};
inline LocalNetworkVitalsTestOffsets localNetworkVitalsTestOffsets(
    const LocalRealmPlayer& original,const std::vector<uint8_t>& bytes) {
    auto p=original;Reader r(bytes.data(),bytes.size());LocalNetworkVitalsTestOffsets out;
    readVitals(r,p);p.mountSpellId=r.u32();p.formSpellId=r.u32();
    out.ghost=r.offset;out.corpseValid=r.offset+1;assert(readDeathState(r,p));
    assert(readVehicle(r,p));out.stand=r.offset;p.standState=r.u8();p.resurrectGuid=r.u64();
    out.runeTypes=r.offset;assert(readRuneTypes(r,p));
    for(auto& offset:out.runeTimers){offset=r.offset;r.u16();}
    out.phase=r.offset;assert(r.u32()==original.phaseMask);
    out.combat=r.offset;r.u8();
    r.u64();r.u8();r.u8();r.u8();const auto petTalents=r.u8(); // LAN158 summon, LAN160 flight, LAN162 pet talents
    for(uint8_t i=0;i<petTalents;++i)r.u32();
    for(int i=0;i<4;++i)r.u32(); // LAN163 pet bar
    {const auto books=r.u8();for(uint8_t i=0;i<books;++i)r.u32(); // LAN241 pet spellbook
     const auto cooldowns=r.u8();for(uint8_t i=0;i<cooldowns;++i){r.u32();r.u32();}} // LAN241 pet cooldowns
    r.u32();r.u32();r.u8(); // breath
    r.u32();r.u8();r.u32();r.u64();r.u8(); // fatigue and quest sharing
    r.u8();r.u8();r.u8();r.u32();r.u32(); // PvP, weather and bind
    r.u8();r.u8();r.u8();r.u32();r.u64();r.u16(); // raid, ram, drunk, channel and override
    assert(r.valid&&r.done());
    assert(out.runeTimers.back()+2==out.phase&&out.phase+4==out.combat);
    return out;
}
}
