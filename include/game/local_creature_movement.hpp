#pragma once
// creature_template_movement's Rooted and InteractionPauseTimer, from generate_creature_movement.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
// and its Ground, Swim and Flight (Unit::isInAccessiblePlaceFor's CanWalk, CanEnterWater, CanFly).
struct LocalCreatureMovement { uint32_t entry, rooted, interactionPauseMs, ground, swim, flight; };
inline constexpr LocalCreatureMovement kLocalCreatureMovement[] = {
#include "game/local_creature_movement_generated.inc"
};
inline const LocalCreatureMovement* localCreatureMovement(uint32_t entry) {
    const auto it = std::lower_bound(std::begin(kLocalCreatureMovement), std::end(kLocalCreatureMovement), entry,
        [](const LocalCreatureMovement& r, uint32_t e) { return r.entry < e; });
    return it != std::end(kLocalCreatureMovement) && it->entry == entry ? &*it : nullptr;
}
// linked_respawn (creature to creature), from generate_linked_respawn.py.
// P16 and LINKED_RESPAWN_CREATURE_TO_GO (linkType 1): the master is a gameobject spawn.
struct LocalLinkedRespawn { uint32_t spawn, master, linkType; };
inline constexpr LocalLinkedRespawn kLocalLinkedRespawns[] = {
#include "game/local_linked_respawn_generated.inc"
};
inline const LocalLinkedRespawn* localLinkedRespawn(uint32_t spawn) {
    const auto it = std::lower_bound(std::begin(kLocalLinkedRespawns), std::end(kLocalLinkedRespawns), spawn,
        [](const LocalLinkedRespawn& r, uint32_t s) { return r.spawn < s; });
    return it != std::end(kLocalLinkedRespawns) && it->spawn == spawn ? &*it : nullptr;
}
/// The creature master of a linkType 0 row (0: none, or a gameobject master).
inline uint32_t localLinkedRespawnMaster(uint32_t spawn) {
    const auto* row = localLinkedRespawn(spawn);
    return row && row->linkType == 0 ? row->master : 0;
}
// creature_formations (FormationMgr), from generate_creature_formations.py.
struct LocalCreatureFormation { uint32_t member, leader, groupAI; };
inline constexpr LocalCreatureFormation kLocalCreatureFormations[] = {
#include "game/local_creature_formations_generated.inc"
};
inline const LocalCreatureFormation* localCreatureFormation(uint32_t spawn) {
    if (!spawn) return nullptr;
    const auto it = std::lower_bound(std::begin(kLocalCreatureFormations), std::end(kLocalCreatureFormations), spawn,
        [](const LocalCreatureFormation& r, uint32_t s) { return r.member < s; });
    return it != std::end(kLocalCreatureFormations) && it->member == spawn ? &*it : nullptr;
}
// creature_template speed_walk / speed_run (rates of 2.5 and 7 yards a second), from generate_creature_speeds.py.
struct LocalCreatureSpeed { uint32_t entry; float walk, run; };
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_CREATURE_MOVEMENT)
extern const LocalCreatureSpeed kLocalCreatureSpeeds[10166];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalCreatureSpeed kLocalCreatureSpeeds[] = {
#else
inline constexpr LocalCreatureSpeed kLocalCreatureSpeeds[] = {
#endif
#include "game/local_creature_speeds_generated.inc"
};
static_assert(sizeof(kLocalCreatureSpeeds) / sizeof(kLocalCreatureSpeeds[0]) == 10166);
#endif
inline LocalCreatureSpeed localCreatureSpeed(uint32_t entry) {
    const auto it = std::lower_bound(std::begin(kLocalCreatureSpeeds), std::end(kLocalCreatureSpeeds), entry,
        [](const LocalCreatureSpeed& r, uint32_t e) { return r.entry < e; });
    return it != std::end(kLocalCreatureSpeeds) && it->entry == entry ? *it : LocalCreatureSpeed{entry, 1.0f, 1.14286f};
}
// creature.spawntimesecs of the spawns whose delay differs from their entry's, from generate_world_respawns.py.
struct LocalWorldRespawn { uint32_t spawn, seconds; };
#if defined(WOWEE_PS4) && !defined(WOWPS_DEFINE_CREATURE_MOVEMENT)
extern const LocalWorldRespawn kLocalWorldRespawns[49155];
#else
#if defined(WOWEE_PS4)
extern constexpr LocalWorldRespawn kLocalWorldRespawns[] = {
#else
inline constexpr LocalWorldRespawn kLocalWorldRespawns[] = {
#endif
#include "game/local_world_respawns_generated.inc"
};
static_assert(sizeof(kLocalWorldRespawns) / sizeof(kLocalWorldRespawns[0]) == 49155);
#endif
inline const LocalWorldRespawn* localWorldRespawn(uint32_t spawn) {
    const auto it = std::lower_bound(std::begin(kLocalWorldRespawns), std::end(kLocalWorldRespawns), spawn,
        [](const LocalWorldRespawn& r, uint32_t s) { return r.spawn < s; });
    return it != std::end(kLocalWorldRespawns) && it->spawn == spawn ? &*it : nullptr;
}
/// 4.1517 a creature's movement template. Without a row: Ground Run (1), Flight None (0) - and Swim 0, because
/// ObjectMgr::LoadCreatureTemplate reads the LEFT JOIN's NULL Swim with Get<bool>() (false).
struct LocalCreatureMobilityTemplate { uint8_t ground=1, swim=0, flight=0; };
inline LocalCreatureMobilityTemplate localCreatureMobilityTemplate(uint32_t entry) {
    LocalCreatureMobilityTemplate t;
    if (const auto* m = localCreatureMovement(entry)) { t.ground = uint8_t(m->ground); t.swim = uint8_t(m->swim); t.flight = uint8_t(m->flight); }
    return t;
}
inline bool localCreatureTemplateRooted(uint32_t entry) { const auto* m = localCreatureMovement(entry); return m && m->rooted; }
/// CreatureMovementData::GetInteractionPauseTimer: the template's, else CONFIG_CREATURE_STOP_FOR_PLAYER (180000 ms).
inline uint32_t localCreatureInteractionPauseMs(uint32_t entry) {
    const auto* m = localCreatureMovement(entry);
    return m && m->interactionPauseMs != 0xFFFFFFFFu ? m->interactionPauseMs : 180000u;
}
}
