#pragma once
#include <array>
#include <cstdint>

namespace wowee::game {

// the arenas' own objects, pinned to AzerothCore 4e80596 Battlegrounds/Zones/BattlegroundBE, NA, RL, DS
// and RV (SetupBattleground's AddObject rows, StartingEventCloseDoors / StartingEventOpenDoors, PostUpdateImpl).
enum class LocalArenaObjectRole : uint8_t {
    Door,          // closed in the preparation, DoorOpen at the start
    OuterDoor,     // BE/NA doors 3-4: spawned closed, never opened
    Buff,          // Shadow Sight trap: SpawnBGObject(i, 90) at the start, 90 s again after it is taken
    DsWaterCollision, DsWater, // Dalaran Sewers' waterfall (194395 the collision, 191877 the water)
    RvElevator, RvFire, RvPillarA, RvPillarB,
};
struct LocalArenaObjectSpawn { uint32_t entry; LocalArenaObjectRole role; float x, y, z, o; };

inline constexpr uint32_t kLocalArenaShadowSightSpell = 34709;
inline constexpr uint32_t kLocalArenaBuffDelayMs = 90000;   // SpawnBGObject(i, 90): also its respawn delay after use

inline constexpr std::array<LocalArenaObjectSpawn, 6> kLocalArenaBladesEdge = {{   // map 562
    {183971, LocalArenaObjectRole::Door, 6287.277f, 282.1877f, 3.810925f, -2.260201f},
    {183973, LocalArenaObjectRole::Door, 6189.546f, 241.7099f, 3.101481f, 0.8813917f},
    {183970, LocalArenaObjectRole::OuterDoor, 6299.116f, 296.5494f, 3.308032f, 0.8813917f},
    {183972, LocalArenaObjectRole::OuterDoor, 6177.708f, 227.3481f, 3.604374f, -2.260201f},
    {184663, LocalArenaObjectRole::Buff, 6249.042f, 275.3239f, 11.22033f, -1.448624f},
    {184664, LocalArenaObjectRole::Buff, 6228.26f, 249.566f, 11.21812f, -0.06981307f},
}};
inline constexpr std::array<LocalArenaObjectSpawn, 6> kLocalArenaNagrand = {{   // map 559
    {183978, LocalArenaObjectRole::Door, 4031.854f, 2966.833f, 12.0462f, -2.648788f},
    {183980, LocalArenaObjectRole::Door, 4081.179f, 2874.97f, 12.00171f, 0.4928045f},
    {183977, LocalArenaObjectRole::OuterDoor, 4023.709f, 2981.777f, 10.70117f, -2.648788f},
    {183979, LocalArenaObjectRole::OuterDoor, 4090.064f, 2858.438f, 10.23631f, 0.4928045f},
    {184663, LocalArenaObjectRole::Buff, 4009.189941f, 2895.250000f, 13.052700f, -1.448624f},
    {184664, LocalArenaObjectRole::Buff, 4103.330078f, 2946.350098f, 13.051300f, -0.06981307f},
}};
inline constexpr std::array<LocalArenaObjectSpawn, 4> kLocalArenaRuinsOfLordaeron = {{   // map 572
    {185918, LocalArenaObjectRole::Door, 1293.561f, 1601.938f, 31.60557f, -1.457349f},
    {185917, LocalArenaObjectRole::Door, 1278.648f, 1730.557f, 31.60557f, 1.684245f},
    {184663, LocalArenaObjectRole::Buff, 1328.719971f, 1632.719971f, 36.730400f, -1.448624f},
    {184664, LocalArenaObjectRole::Buff, 1243.300049f, 1699.170044f, 34.872601f, -0.06981307f},
}};
inline constexpr std::array<LocalArenaObjectSpawn, 6> kLocalArenaDalaranSewers = {{   // map 617
    {192642, LocalArenaObjectRole::Door, 1350.95f, 817.2f, 20.8096f, 3.15f},
    {192643, LocalArenaObjectRole::Door, 1232.65f, 764.913f, 20.0729f, 6.3f},
    {194395, LocalArenaObjectRole::DsWaterCollision, 1291.56f, 790.837f, 7.1f, 3.14238f},
    {191877, LocalArenaObjectRole::DsWater, 1291.56f, 790.837f, 7.1f, 3.14238f},
    {184663, LocalArenaObjectRole::Buff, 1291.7f, 813.424f, 7.11472f, 4.64562f},
    {184664, LocalArenaObjectRole::Buff, 1291.7f, 768.911f, 7.11472f, 1.55194f},
}};
inline constexpr std::array<LocalArenaObjectSpawn, 16> kLocalArenaRingOfValor = {{   // map 618
    {194582, LocalArenaObjectRole::RvElevator, 763.536377f, -294.535767f, 0.505383f, 3.141593f},
    {194586, LocalArenaObjectRole::RvElevator, 763.506348f, -273.873352f, 0.505383f, 0.0f},
    {184663, LocalArenaObjectRole::Buff, 735.551819f, -284.794678f, 28.276682f, 0.034906f},
    {184664, LocalArenaObjectRole::Buff, 791.224487f, -284.794464f, 28.276682f, 2.600535f},
    {192704, LocalArenaObjectRole::RvFire, 743.543457f, -283.799469f, 28.286655f, 3.141593f},
    {192705, LocalArenaObjectRole::RvFire, 782.971802f, -283.799469f, 28.286655f, 3.141593f},
    {192388, LocalArenaObjectRole::RvFire, 743.711060f, -284.099609f, 27.542587f, 3.141593f},
    {192387, LocalArenaObjectRole::RvFire, 783.221252f, -284.133362f, 27.535686f, 0.0f},
    {192393, LocalArenaObjectRole::RvPillarA, 763.664551f, -261.872986f, 26.686588f, 0.0f},     // gear 1
    {192394, LocalArenaObjectRole::RvPillarA, 763.578979f, -306.146149f, 26.665222f, 3.141593f}, // gear 2
    {192389, LocalArenaObjectRole::RvPillarB, 700.722290f, -283.990662f, 39.517582f, 3.141593f}, // pulley 1
    {192390, LocalArenaObjectRole::RvPillarB, 826.303833f, -283.996429f, 39.517582f, 0.0f},      // pulley 2
    {194583, LocalArenaObjectRole::RvPillarA, 763.632385f, -306.162384f, 25.909504f, 3.141593f}, // axe
    {194584, LocalArenaObjectRole::RvPillarB, 723.644287f, -284.493256f, 24.648525f, 3.141593f}, // arena
    {194585, LocalArenaObjectRole::RvPillarA, 763.611145f, -261.856750f, 25.909504f, 0.0f},      // lightning
    {194587, LocalArenaObjectRole::RvPillarB, 802.211609f, -284.493256f, 24.648525f, 0.0f},      // ivory
}};

// BattlegroundDS: the waterfall comes after 30-60 s, warns 5 s (the water, no collision), stands 30 s.
inline constexpr uint32_t kLocalDsWaterfallMinMs = 30000, kLocalDsWaterfallMaxMs = 60000,
    kLocalDsWaterfallWarningMs = 5000, kLocalDsWaterfallMs = 30000;
// BattlegroundDS's Water Spouts (28567, combat reach 1): the waterfall one casts Water Spout 58873 every 1.5 s while
// the waterfall stands (KNOCK_BACK, radius 5: MiscValue 200 / 10 = 20 yd/s away, (34 + 1) / 10 = 3.5 up); the pipe
// ones cast Flush 57405 (radius 40) 5 s after the start and 3 s later - spell_gen_ds_flush_knockback (61698) knocks
// each player from (the spout's x, the player's y) at 20 + (40 - distance) yd/s, 8 up. AreaTrigger 5347/5348 (the
// pipe mouths, 8 yd) reset the count once both flushes ran.
struct LocalArenaPoint { float x, y, z; };
inline constexpr LocalArenaPoint kLocalDsWaterfallSpout{1291.76f, 791.02f, 7.115f};
inline constexpr std::array<LocalArenaPoint, 2> kLocalDsPipeSpouts = {{{1369.977f, 817.2882f, 16.08718f}, {1212.833f, 765.3871f, 16.09484f}}};
inline constexpr std::array<LocalArenaPoint, 2> kLocalDsPipeTriggers = {{{1249.43f, 764.601f, 21.466f}, {1333.51f, 817.031f, 21.39f}}};
inline constexpr float kLocalDsPipeTriggerRadius = 8.f, kLocalDsSpoutCombatReach = 1.f;
inline constexpr uint32_t kLocalDsWaterSpoutMs = 1500, kLocalDsPipeFirstMs = 5000, kLocalDsPipeDelayMs = 3000, kLocalDsPipeCount = 2;
inline constexpr float kLocalDsWaterSpoutRadius = 5.f, kLocalDsWaterSpoutXY = 20.f, kLocalDsWaterSpoutZ = 3.5f;
inline constexpr float kLocalDsFlushRadius = 40.f, kLocalDsFlushZ = 8.f;

// Each arena's HandleAreaTrigger "OUTSIDE OF ARENA, TELEPORT!": AreaTrigger.dbc's volume (a sphere of the radius,
// else the box of its sizes turned by its orientation) and the NearTeleportTo target (keepFacing: the player's own).
struct LocalArenaTeleportTrigger {
    uint32_t id, mapId; float x, y, z, radius, boxX, boxY, boxZ, boxO; float toX, toY, toZ, toO; bool keepFacing;
};
inline constexpr std::array<LocalArenaTeleportTrigger, 31> kLocalArenaTeleportTriggers = {{

}};

// BattlegroundRV: elevators rise 20.5 s, the fire opens for 5 s, then 20 s to the first pillar switch, every 25 s after.
inline constexpr uint32_t kLocalRvFirstMs = 20500, kLocalRvCloseFireMs = 5000, kLocalRvFireToPillarMs = 20000,
    kLocalRvPillarSwitchMs = 25000;

} // namespace wowee::game
