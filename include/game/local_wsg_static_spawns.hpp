#pragma once
#include <array>
#include <cstdint>

namespace wowee::game {
// Static object transforms from AzerothCore WotLK 3.3.5a, pinned
// BattlegroundWS.cpp revision 4e80596cdaa21fa31830522f6f2d7ed8750bfffd.
// Buff respawns are the pinned worldserver.conf defaults. Deployments may
// configure another delay in AzerothCore; this standalone runtime uses these
// source defaults until it has an equivalent local setting.
struct LocalWsgStaticSpawn {
    uint32_t entry=0, spell=0, respawnMs=0;
    float x=0,y=0,z=0,orientation=0;
};

inline constexpr std::array<LocalWsgStaticSpawn,6> kLocalWsgBuffSpawns={{
    {179871,23451,150000,1449.93f,1470.71f,342.6346f,-1.64061f},
    {179871,23451,150000,1005.171f,1447.946f,335.9032f,1.64061f},
    {179904,23493,20000,1317.506f,1550.851f,313.2344f,-0.2617996f},
    {179904,23493,20000,1110.451f,1353.656f,316.5181f,-0.6806787f},
    {179905,23505,120000,1320.09f,1378.79f,314.7532f,1.186824f},
    {179905,23505,120000,1139.688f,1560.288f,306.8432f,-2.443461f},
}};

inline constexpr std::array<LocalWsgStaticSpawn,10> kLocalWsgGateSpawns={{
    {179918,0,0,1503.335f,1493.466f,352.1888f,3.115414f},
    {179919,0,0,1492.478f,1457.912f,342.9689f,3.115414f},
    {179920,0,0,1468.503f,1494.357f,351.8618f,3.115414f},
    {179921,0,0,1471.555f,1458.778f,362.6332f,3.115414f},
    {180322,0,0,1492.347f,1458.34f,342.3712f,-0.03490669f},
    {180322,0,0,1503.466f,1493.367f,351.7352f,-0.03490669f},
    {179916,0,0,949.1663f,1423.772f,345.6241f,-0.5756807f},
    {179917,0,0,953.0507f,1459.842f,340.6526f,-1.99662f},
    {180322,0,0,949.9523f,1422.751f,344.9273f,0.0f},
    {180322,0,0,950.7952f,1459.583f,342.1523f,0.05235988f},
}};

static_assert(kLocalWsgBuffSpawns.size()==6&&kLocalWsgGateSpawns.size()==10);
}
