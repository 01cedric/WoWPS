#pragma once
#include "game/local_arathi_basin.hpp"

namespace wowee::game {
// Exact AC 4e80596 BattlegroundAB.h SpiritGuidePos, distinct from graveyard
// teleport positions and clickable banner coordinates.
inline constexpr std::array<LocalAbPosition,7> kLocalAbSpiritGuidePositions = {{
    {1200.03f,1171.09f,-56.47f,5.15f},
    {1017.43f,960.61f,-42.95f,4.88f},
    {833.00f,793.00f,-57.25f,5.27f},
    {775.17f,1206.40f,15.79f,1.90f},
    {1207.48f,787.00f,-83.36f,5.51f},
    {1354.05f,1275.48f,-11.30f,4.77f},
    {714.61f,646.15f,-10.87f,4.34f},
}};
struct LocalAbSpiritGuideSlot {
    uint32_t graveyard=0;
    LocalAbTeam team=LocalAbTeam::Neutral;
    LocalAbPosition position{};
    uint32_t creatureEntry() const {
        return team==LocalAbTeam::Alliance?13116u:team==LocalAbTeam::Horde?13117u:0u;
    }
};
// Desired guide ownership only. Identity/epoch allocation, delayed relocation
// before deletion and the resurrection queue are host-runtime responsibilities.
inline std::array<LocalAbSpiritGuideSlot,7> localAbSpiritGuideLayout(const LocalArathiBasin& state) {
    std::array<LocalAbSpiritGuideSlot,7> slots{};
    for(size_t i=0;i<slots.size();++i) {
        slots[i].position=kLocalAbSpiritGuidePositions[i];
        slots[i].graveyard=i<5?kLocalAbNodeGraveyards[i]:kLocalAbStartingGraveyards[i-5];
    }
    if(!state.active()||state.finished())return slots;
    slots[5].team=LocalAbTeam::Alliance;slots[6].team=LocalAbTeam::Horde;
    for(size_t i=0;i<state.nodes().size();++i) {
        const auto& node=state.nodes()[i];
        if((node.phase==LocalAbNodePhase::AllianceOccupied&&node.owner==LocalAbTeam::Alliance)||
           (node.phase==LocalAbNodePhase::HordeOccupied&&node.owner==LocalAbTeam::Horde))
            slots[i].team=node.owner;
    }
    return slots;
}
} // namespace wowee::game
