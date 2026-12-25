#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace wowee::game {

// AreaTable.dbc for the open world's PvP state (Player::UpdateZone / UpdateArea, AzerothCore 4e80596): the
// areas flagged AREA_FLAG_SANCTUARY (0x800; AreaTableEntry::IsSanctuary, plus all of Ebon Hold, map 609) and the
// zones flagged AREA_FLAG_CAPITAL (0x100) with their team (AREATEAM_ALLY 2, AREATEAM_HORDE 4). A normal (PvE)
// realm makes only the other team's capitals a hostile area.
inline constexpr std::array<uint32_t, 40> kLocalSanctuaryAreas = {{
    3539, 3703, 3896, 3897, 3898, 3899, 4281, 4395, 4560, 4564, 4567, 4568,
    4569, 4570, 4598, 4599, 4601, 4613, 4614, 4616, 4618, 4619, 4620, 4632,
    4637, 4638, 4658, 4666, 4667, 4669, 4670, 4671, 4672, 4673, 4674, 4676,
    4677, 4739, 4740, 4862,
}};
struct LocalCapitalZone { uint32_t zone; uint8_t team; };
inline constexpr std::array<LocalCapitalZone, 8> kLocalCapitalZones = {{
    {1497, 4}, {1519, 2}, {1537, 2}, {1637, 4}, {1638, 4}, {1657, 2}, {3487, 4}, {3557, 2},
}};
inline constexpr uint32_t kLocalEbonHoldMap = 609;
// the areas flagged AREA_FLAG_ARENA (0x80; Player::UpdateArea's pvpInfo.IsInFFAPvPArea): Gurubashi's Battle
// Ring, the Rumble Cage, the Maul, Nagrand's Arena Floor, the Circle of Blood and the arena maps' own.
inline constexpr std::array<uint32_t, 11> kLocalFfaPvpAreas = {{2177, 2857, 3217, 3237, 3698, 3701, 3702, 3855, 3968, 4378, 4406}};
inline bool localFfaPvpArea(uint32_t area) {
    return area && std::binary_search(kLocalFfaPvpAreas.begin(), kLocalFfaPvpAreas.end(), area);
}
inline bool localSanctuaryArea(uint32_t mapId, uint32_t area) {
    return mapId == kLocalEbonHoldMap || (area && std::binary_search(kLocalSanctuaryAreas.begin(), kLocalSanctuaryAreas.end(), area));
}
// AREATEAM_ALLY / AREATEAM_HORDE of a capital zone, 0 for any other zone.
inline uint8_t localCapitalTeam(uint32_t zone) {
    for (const auto& c : kLocalCapitalZones) if (c.zone == zone) return c.team;
    return 0;
}

} // namespace wowee::game
