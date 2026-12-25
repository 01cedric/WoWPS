#pragma once
// the five-player dungeons' heroic difficulty (DUNGEON_DIFFICULTY_HEROIC): MapDifficulty.dbc difficulty 1,
// dungeon_access_template / _requirements difficulty 1 and creature_template difficulty_entry_1, from
// generate_heroic_dungeons.py.
#include "game/local_instance_content.hpp"
#include <vector>
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>
namespace wowee::game {
struct LocalHeroicMap { uint32_t mapId, difficulty, resetDays, maxPlayers, minLevel, maxLevel; const char* errorText; };
inline constexpr LocalHeroicMap kLocalHeroicMaps[] = {
#include "game/local_heroic_maps_generated.inc"
};
struct LocalDifficultyAccessRequirement { uint32_t mapId, difficulty, type, id, faction, leaderOnly; const char* note; };
inline constexpr LocalDifficultyAccessRequirement kLocalHeroicAccess[] = {
#include "game/local_heroic_access_generated.inc"
};
struct LocalHeroicCreature { uint32_t entry, difficulty, heroicEntry, minLevel, maxLevel, instanceBind; };
inline constexpr LocalHeroicCreature kLocalHeroicCreatures[] = {
#include "game/local_heroic_creatures_generated.inc"
};
struct LocalHeroicLevel { uint32_t entry, level, health, damage, armor; };
inline constexpr LocalHeroicLevel kLocalHeroicLevels[] = {
#include "game/local_heroic_creature_levels_generated.inc"
};
/// MapDifficulty.dbc's row of a difficulty above normal (a party map's 1, a raid's 1-3); null otherwise.
inline const LocalHeroicMap* localDifficultyMap(uint32_t mapId,uint32_t difficulty) {
    for(const auto& r:kLocalHeroicMaps)if(r.mapId==mapId&&r.difficulty==difficulty)return &r;
    return nullptr;
}
inline const LocalHeroicMap* localHeroicMap(uint32_t mapId) { return localDifficultyMap(mapId,1); }
/// 4.1051 GetDownscaledMapDifficultyData: a raid's heroic falls back to its normal size, any other mode one step.
inline uint8_t localDownscaledDifficulty(uint32_t mapId,uint8_t difficulty,bool raid) {
    while(difficulty&&!localDifficultyMap(mapId,difficulty))difficulty=uint8_t(raid&&difficulty>=2?difficulty-2:difficulty-1);
    return difficulty;
}
/// InstanceSave's difficulty: Icecrown Citadel, Trial of the Crusader and the Ruby Sanctum keep 10 and 10 heroic
/// (25 and 25 heroic) on one save (IsSharedDifficultyMap: difficulty % 2).
inline uint8_t localDifficultySaveKey(uint32_t mapId,uint8_t difficulty) {
    return mapId==631||mapId==649||mapId==724?uint8_t(difficulty%2):difficulty;
}
/// Whether a difficulty is a heroic one: a party map's 1, a raid's 2 and 3.
inline bool localDifficultyHeroic(uint8_t difficulty,bool raid) { return raid?difficulty>=2:difficulty==1; }
inline std::vector<LocalInstanceAccessRequirement> localDifficultyAccessRequirements(uint32_t mapId,uint32_t difficulty) {
    std::vector<LocalInstanceAccessRequirement> rows;
    for(const auto& r:kLocalHeroicAccess)if(r.mapId==mapId&&r.difficulty==difficulty)rows.push_back({r.mapId,r.type,r.id,r.faction,r.leaderOnly,r.note});
    return rows;
}
/// Creature::InitEntry: difficulty_entry_N of the spawn mode, else the next lower mode's (a raid's heroic its
/// normal size); null for the normal template.
inline const LocalHeroicCreature* localDifficultyCreature(uint32_t entry,uint8_t difficulty,bool raid) {
    while(difficulty) {
        for(const auto& r:kLocalHeroicCreatures)if(r.entry==entry&&r.difficulty==difficulty)return &r;
        difficulty=uint8_t(raid&&difficulty>=2?difficulty-2:difficulty-1);
    }
    return nullptr;
}
inline const LocalHeroicCreature* localHeroicCreatureByHeroicEntry(uint32_t heroicEntry) {
    for(const auto& r:kLocalHeroicCreatures)if(r.heroicEntry==heroicEntry)return &r;
    return nullptr;
}
inline const LocalHeroicLevel* localHeroicLevel(uint32_t heroicEntry,uint32_t level) {
    const auto it=std::lower_bound(std::begin(kLocalHeroicLevels),std::end(kLocalHeroicLevels),std::pair{heroicEntry,level},
        [](const auto& r,const std::pair<uint32_t,uint32_t>& k){return r.entry<k.first||(r.entry==k.first&&r.level<k.second);});
    return it!=std::end(kLocalHeroicLevels)&&it->entry==heroicEntry&&it->level==level?&*it:nullptr;
}
}
