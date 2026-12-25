#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>

namespace wowee::game {
// BattlegroundAV's own spawn tables (AzerothCore 4e80596 BattlegroundAV.h), generated unchanged by
// tools/local_realm/generate_alterac_valley.py: the pinned world database has no Alterac Valley spawns.
struct LocalAvPosition { float x, y, z, orientation; };
struct LocalAvStaticCreature { uint32_t entry; float x, y, z, orientation; };
inline constexpr LocalAvPosition kLocalAvObjectPos[] = {
#define LOCAL_AV_OBJECT_POS
#include "game/local_alterac_valley_generated.inc"
#undef LOCAL_AV_OBJECT_POS
};
inline constexpr LocalAvPosition kLocalAvCreaturePos[] = {
#define LOCAL_AV_CREATURE_POS
#include "game/local_alterac_valley_generated.inc"
#undef LOCAL_AV_CREATURE_POS
};
inline constexpr LocalAvStaticCreature kLocalAvStaticCreatures[] = {
#define LOCAL_AV_STATIC_CREATURES
#include "game/local_alterac_valley_generated.inc"
#undef LOCAL_AV_STATIC_CREATURES
};
inline constexpr uint32_t kLocalAvCreatureInfo[] = {
#define LOCAL_AV_CREATURE_INFO
#include "game/local_alterac_valley_generated.inc"
#undef LOCAL_AV_CREATURE_INFO
};
static_assert(std::size(kLocalAvCreaturePos) == 321 && std::size(kLocalAvStaticCreatures) == 123 && std::size(kLocalAvCreatureInfo) == 48);
// AV_CPLACE_SPIRIT_*: the seven node guides and the two main ones are the first nine creature places.
inline constexpr size_t kLocalAvSpiritPlaces = 9;
} // namespace wowee::game
