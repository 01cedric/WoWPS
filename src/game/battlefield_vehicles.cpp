#include "game/battlefield_vehicles.hpp"
#include "pipeline/dbc_loader.hpp"

#include <algorithm>

namespace wowee {
namespace game {

void BattlefieldVehicles::load(const pipeline::DBCFile* dbc) {
    if (!dbc || !dbc->isLoaded() || dbc->getFieldCount() < 2) return;
    for (uint32_t r = 0; r < dbc->getRecordCount(); ++r) flags_[dbc->getUInt32(r, 0)] = dbc->getUInt32(r, 1);
}

const char* BattlefieldVehicles::vehicleType(uint32_t vehicleId) const {
    auto it = flags_.find(vehicleId);
    return (it != flags_.end() && (it->second & kAllowPitching)) ? "Fly" : "Drive";
}

std::vector<BattlefieldVehicles::Info> BattlefieldVehicles::list(const std::vector<Unit>& units, uint64_t playerVehicle) const {
    std::vector<Info> out;
    for (const auto& u : units) {
        if (!u.vehicleId) continue;
        Info i;
        i.guid = u.guid;
        i.x = u.x; i.y = u.y; i.orientation = u.orientation;
        i.name = u.name;
        i.vehicleType = vehicleType(u.vehicleId);
        i.possessed = (u.unitFlags & kUnitFlagPossessed) != 0;
        i.isPlayer = playerVehicle != 0 && u.guid == playerVehicle;
        i.alive = u.health > 0;
        out.push_back(std::move(i));
    }
    std::sort(out.begin(), out.end(), [](const Info& a, const Info& b) { return a.guid < b.guid; });
    return out;
}

} // namespace game
} // namespace wowee
