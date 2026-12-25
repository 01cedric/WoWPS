#pragma once

// SMSG_WEATHER carries AzerothCore's WeatherState (Weather.h: 0 fine, 1 fog, 3/4/5 light/medium/
// heavy rain, 6/7/8 snow, 22/41/42 sandstorm, 86 thunders, 90 black rain, 106 black snow), the same ids
// as the client's Weather.dbc rows. The renderer and the local realm work in categories (0 clear,
// 1 rain, 2 snow, 3 storm); these two functions translate between them.

#include <cstdint>

namespace wowee::game {

/// The renderer's category of a WeatherState: fog and unknown states draw nothing.
constexpr uint32_t weatherCategory(uint32_t state) {
    switch (state) {
    case 3: case 4: case 5: case 86: case 90: return 1;   // rain, thunders, black rain
    case 6: case 7: case 8: case 106: return 2;           // snow, black snow
    case 22: case 41: case 42: return 3;                  // sandstorm
    default: return 0;                                    // fine, fog
    }
}

/// AzerothCore Weather::GetWeatherState for a category and grade (0..1): below 0.27 fine, then
/// light below 0.40, medium below 0.70, heavy above.
constexpr uint32_t weatherStateFor(uint32_t category, float grade) {
    if (grade < 0.27f || category == 0 || category > 3) return 0;
    const uint32_t step = grade < 0.40f ? 0u : grade < 0.70f ? 1u : 2u;
    switch (category) {
    case 1: return 3 + step;
    case 2: return 6 + step;
    default: return step == 0 ? 22u : step == 1 ? 41u : 42u;
    }
}

/// Whether an id is one of AzerothCore's WeatherState values.
constexpr bool isWeatherState(uint32_t state) {
    switch (state) {
    case 0: case 1: case 3: case 4: case 5: case 6: case 7: case 8:
    case 22: case 41: case 42: case 86: case 90: case 106: return true;
    default: return false;
    }
}

} // namespace wowee::game
