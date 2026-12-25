#pragma once
// creature.spawnMask of the difficulty maps: the catalog's spawns a harder mode leaves out and the spawns
// only harder modes have, from generate_spawn_difficulty.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalSpawnDifficulty { uint32_t guid, spawnMask, entry, mapId; float x, y, z, orientation, wanderDistance; uint32_t movementType, inCatalog; };
inline constexpr LocalSpawnDifficulty kLocalSpawnDifficulties[] = {
#include "game/local_spawn_difficulty_generated.inc"
};
inline const LocalSpawnDifficulty* localSpawnDifficulty(uint32_t guid) {
    const auto it=std::lower_bound(std::begin(kLocalSpawnDifficulties),std::end(kLocalSpawnDifficulties),guid,
        [](const LocalSpawnDifficulty& r,uint32_t g){return r.guid<g;});
    return it!=std::end(kLocalSpawnDifficulties)&&it->guid==guid?&*it:nullptr;
}
/// Whether the spawn exists in spawn mode `difficulty` (a spawn without a row: in every mode).
inline bool localSpawnInDifficulty(uint32_t guid,uint8_t difficulty) {
    const auto* row=localSpawnDifficulty(guid);
    return !row||(row->spawnMask&(1u<<difficulty));
}
}
