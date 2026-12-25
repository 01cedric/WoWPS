#pragma once
#include <cstdint>
namespace wowee::game {
// Match generate_npc_spell_profiles.py's R7_INERT_EFFECTS for WotLK.
// Exclude only the listed slots when admitting an NPC spell. The remaining
// effects still need full decoding. Quest scenes and nested Mana Bomb ticks
// require their own handlers and are not simulated by this allowlist.
inline constexpr bool localNpcSceneSlot(uint32_t spell, uint32_t index) {
    switch (spell) {
        case 55290u: return index == 1;
        case 43056u:
        case 35957u: return index == 1 || index == 2;
        case 35958u: return index == 0 || index == 1;
        case 35513u: return index == 2;
        default: return false;
    }
}
}
