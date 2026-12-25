#pragma once

// The siege vehicles on the battlefield map (Wintergrasp, Strand of the Ancients, Isle of
// Conquest): GetNumBattlefieldVehicles / GetBattlefieldVehicleInfo(i) -> x, y, unitName,
// isPossessed, vehicleType, orientation, isPlayer, isAlive.
//
// AzerothCore sends no vehicle list: a vehicle is a unit whose create block carries
// UPDATEFLAG_VEHICLE with its Vehicle.dbc id and orientation. The map shows the ones the client
// can see. A vehicle being driven carries UNIT_FLAG_POSSESSED (0x01000000; Unit::SetCharmedBy
// with CHARM_TYPE_VEHICLE). vehicleType is the key WorldMapFrame's VEHICLE_TEXTURES table looks
// up; this client answers "Fly" for a Vehicle.dbc row with VEHICLE_FLAG_ALLOW_PITCHING (free
// pitch: the flying machines) and "Drive" otherwise - its reading, not a documented column.

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace wowee {
namespace pipeline { class DBCFile; }
namespace game {

class BattlefieldVehicles {
public:
    static constexpr uint32_t kAllowPitching = 0x10;
    static constexpr uint32_t kUnitFlagPossessed = 0x01000000;

    struct Unit {
        uint64_t guid = 0;
        uint32_t vehicleId = 0;
        float x = 0.0f, y = 0.0f, orientation = 0.0f;
        std::string name;
        uint32_t unitFlags = 0;
        uint32_t health = 0;
    };
    struct Info {
        uint64_t guid = 0;
        float x = 0.0f, y = 0.0f, orientation = 0.0f;
        std::string name, vehicleType;
        bool possessed = false, isPlayer = false, alive = false;
    };

    /// Vehicle.dbc: 0 ID, 1 Flags.
    void load(const pipeline::DBCFile* vehicleDbc);
    void setFlags(uint32_t vehicleId, uint32_t flags) { flags_[vehicleId] = flags; }

    [[nodiscard]] const char* vehicleType(uint32_t vehicleId) const;
    /// The vehicles among `units` (those with a vehicle id), sorted by GUID for a stable order;
    /// `playerVehicle` is the one the player is in (isPlayer).
    [[nodiscard]] std::vector<Info> list(const std::vector<Unit>& units, uint64_t playerVehicle) const;

private:
    std::unordered_map<uint32_t, uint32_t> flags_;
};

} // namespace game
} // namespace wowee
