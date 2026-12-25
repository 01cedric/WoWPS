#include "game/battlefield_flags.hpp"

namespace wowee {
namespace game {

std::vector<BattlefieldFlags::Flag> BattlefieldFlags::resolve(const std::vector<Carrier>& carriers, const TeamOf& teamOf) {
    std::vector<Flag> out;
    if (carriers.size() >= 2) {
        out.push_back({carriers[0].guid, carriers[0].x, carriers[0].y, "AllianceFlag"});
        out.push_back({carriers[1].guid, carriers[1].x, carriers[1].y, "HordeFlag"});
        return out;
    }
    if (carriers.size() == 1) {
        const int team = teamOf ? teamOf(carriers[0].guid) : -1;
        if (team == 1) out.push_back({carriers[0].guid, carriers[0].x, carriers[0].y, "AllianceFlag"});
        else if (team == 0) out.push_back({carriers[0].guid, carriers[0].x, carriers[0].y, "HordeFlag"});
        // Unknown carrier (not in view): which flag it is cannot be told, so none is drawn.
    }
    return out;
}

int BattlefieldFlags::teamOfRace(uint8_t race) {
    switch (race) {
    case 1: case 3: case 4: case 7: case 11: return 0;
    case 2: case 5: case 6: case 8: case 10: return 1;
    default: return -1;
    }
}

} // namespace game
} // namespace wowee
