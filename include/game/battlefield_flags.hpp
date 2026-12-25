#pragma once

// The flag carriers on the battlefield map (Blizzard_BattlefieldMinimap and the world map:
// GetNumBattlefieldFlagPositions / GetBattlefieldFlagPosition).
//
// AzerothCore WorldSession::HandleBattlegroundPlayerPositionsOpcode answers
// MSG_BATTLEGROUND_PLAYER_POSITIONS with a zero player count, then the carriers: the picker of the
// Alliance flag (GetFlagPickerGUID(TEAM_ALLIANCE)) first if there is one, then the picker of the
// Horde flag - each guid, x, y. With both present the order says which flag is which; with one,
// the carrier's own team does: a Horde player can only be carrying the Alliance flag.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace wowee {
namespace game {

class BattlefieldFlags {
public:
    struct Carrier { uint64_t guid = 0; float x = 0.0f, y = 0.0f; };
    struct Flag { uint64_t carrier = 0; float x = 0.0f, y = 0.0f; std::string token; };

    /// 0 Alliance, 1 Horde, -1 unknown.
    using TeamOf = std::function<int(uint64_t guid)>;

    /// The carriers block of the packet, in its order.
    static std::vector<Flag> resolve(const std::vector<Carrier>& carriers, const TeamOf& teamOf);

    /// Team of a playable race (ChrRaces): Horde 2, 5, 6, 8, 10; Alliance 1, 3, 4, 7, 11; -1 otherwise.
    static int teamOfRace(uint8_t race);
};

} // namespace game
} // namespace wowee
