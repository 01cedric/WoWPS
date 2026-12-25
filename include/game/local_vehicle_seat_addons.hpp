#pragma once
// vehicle_seat_addon's exit parameters (tools/local_realm/generate_vehicle_seat_addons.py).
#include <cstdint>

namespace wowee::game {
struct LocalVehicleSeatExit { uint32_t vehicleId, seat, parameter; float x, y, z, o; };
inline constexpr LocalVehicleSeatExit kLocalVehicleSeatExits[] = {
#include "game/local_vehicle_seat_addons_generated.inc"
    {0u, 0u, 0u, 0.f, 0.f, 0.f, 0.f}};
inline const LocalVehicleSeatExit* localVehicleSeatExit(uint32_t vehicleId, uint32_t seat) {
    for (const auto& r : kLocalVehicleSeatExits) if (r.parameter && r.vehicleId == vehicleId && r.seat == seat) return &r;
    return nullptr;
}
}
