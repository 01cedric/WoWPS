#pragma once
// item_template.duration and ITEM_FLAGS_CU_DURATION_REAL_TIME, from generate_item_durations.py.
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace wowee::game {
struct LocalItemDuration { uint32_t item, seconds, realTime; };
inline constexpr LocalItemDuration kLocalItemDurations[] = {
#include "game/local_item_durations_generated.inc"
};
// item_template Map / Area (Item::IsLimitedToAnotherMapOrZone), from generate_item_zone_limits.py.
struct LocalItemZoneLimit { uint32_t item, map, area; };
inline constexpr LocalItemZoneLimit kLocalItemZoneLimits[] = {
#include "game/local_item_zone_limits_generated.inc"
};
inline bool localItemLimitedElsewhere(uint32_t item, uint32_t mapId, uint32_t zoneId) {
    const auto it = std::lower_bound(std::begin(kLocalItemZoneLimits), std::end(kLocalItemZoneLimits), item,
        [](const LocalItemZoneLimit& r, uint32_t i) { return r.item < i; });
    return it != std::end(kLocalItemZoneLimits) && it->item == item &&
           ((it->map && it->map != mapId) || (it->area && it->area != zoneId));
}
inline const LocalItemDuration* localItemDuration(uint32_t item) {
    const auto it = std::lower_bound(std::begin(kLocalItemDurations), std::end(kLocalItemDurations), item,
        [](const LocalItemDuration& r, uint32_t i) { return r.item < i; });
    return it != std::end(kLocalItemDurations) && it->item == item ? &*it : nullptr;
}
}
