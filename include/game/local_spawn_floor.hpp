#pragma once
#include <cmath>
#include <optional>

namespace wowee::game {
// Only positive evidence of a buried outdoor spawn warrants a relocation.
// A missing tile, an intentional hole or a supporting floor in a lower room
// is not evidence. A ceiling above the feet is not a supporting floor.
inline bool buriedOutdoorSpawn(float feet, std::optional<float> surface,
                               std::optional<float> solidFloor, bool hole, bool interior) {
    if (hole || interior || !surface || !std::isfinite(*surface) || !std::isfinite(feet) ||
        *surface <= feet + 2.f) return false;
    if (solidFloor && std::isfinite(*solidFloor) &&
        *solidFloor <= feet + 1.5f && *solidFloor >= feet - 15.f) return false;
    return true;
}
}
