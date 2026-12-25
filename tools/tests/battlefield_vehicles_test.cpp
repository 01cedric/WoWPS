// 4.1896 GetNumBattlefieldVehicles / GetBattlefieldVehicleInfo (BattlefieldMinimap and the world
// map's vehicle icons) over game::BattlefieldVehicles: units with a Vehicle.dbc id from
// UPDATEFLAG_VEHICLE, UNIT_FLAG_POSSESSED for a driven vehicle (AzerothCore Unit::SetCharmedBy with
// CHARM_TYPE_VEHICLE), the player's own vehicle, and Fly/Drive by VEHICLE_FLAG_ALLOW_PITCHING.
#include "game/battlefield_vehicles.hpp"
#include "synthetic_dbc.hpp"

using testdbc::check;
using wowee::game::BattlefieldVehicles;

int main(int argc, char** argv) {
    BattlefieldVehicles v;
    auto dbc = testdbc::make(2, {{int64_t(244), int64_t(0x40)}, {int64_t(158), int64_t(0x10 | 0x4)}});
    v.load(dbc.get());
    check(std::string(v.vehicleType(244)) == "Drive" && std::string(v.vehicleType(158)) == "Fly",
          "a free-pitching vehicle flies, the rest drive");
    check(std::string(v.vehicleType(9999)) == "Drive", "an unknown row drives");

    std::vector<BattlefieldVehicles::Unit> units = {
        {0x30, 244, 10, 20, 1.5f, "Siege Engine", BattlefieldVehicles::kUnitFlagPossessed, 100},
        {0x10, 158, 30, 40, 0.0f, "Flying Machine", 0, 50},
        {0x20, 0, 50, 60, 0.0f, "Guard", 0, 100},
        {0x40, 244, 70, 80, 0.0f, "Wreck", 0, 0},
    };
    const auto list = v.list(units, 0x30);
    check(list.size() == 3, "only units with a vehicle id are listed");
    check(list[0].guid == 0x10 && list[1].guid == 0x30, "a stable GUID order");
    check(list[1].possessed && list[1].isPlayer && list[1].vehicleType == "Drive" && list[1].orientation == 1.5f,
          "the player's siege engine: possessed, isPlayer, orientation kept");
    check(!list[0].possessed && !list[0].isPlayer && list[0].alive && list[0].vehicleType == "Fly", "an empty flying machine");
    check(!list[2].alive, "a destroyed vehicle reports isAlive false");

    const auto dir = testdbc::clientDir(argc, argv);
    if (auto real = testdbc::load(dir, "Vehicle.dbc")) {
        BattlefieldVehicles c;
        c.load(real.get());
        size_t fly = 0, total = real->getRecordCount();
        for (uint32_t r = 0; r < total; ++r) fly += std::string(c.vehicleType(real->getUInt32(r, 0))) == "Fly";
        check(total > 300 && fly > 0 && fly < total, "client: Vehicle.dbc read, some rows fly and most drive");
    } else {
        std::printf("SKIP no client DBCs in %s\n", dir.c_str());
    }
    return testdbc::finish();
}
