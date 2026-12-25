#pragma once
// game_weather and Weather::ReGenerate (Weather.cpp), from generate_zone_weather.py.
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <random>
namespace wowee::game {
struct LocalZoneWeatherChances { uint32_t rain, snow, storm; };
struct LocalZoneWeather { uint32_t zone; LocalZoneWeatherChances seasons[4]; };
inline constexpr LocalZoneWeather kLocalZoneWeather[] = {
#include "game/local_zone_weather_generated.inc"
};
inline const LocalZoneWeather* localZoneWeather(uint32_t zone) {
    const auto it = std::lower_bound(std::begin(kLocalZoneWeather), std::end(kLocalZoneWeather), zone,
        [](const LocalZoneWeather& r, uint32_t z) { return r.zone < z; });
    return it != std::end(kLocalZoneWeather) && it->zone == zone ? &*it : nullptr;
}
/// WEATHER_TYPE_FINE 0, RAIN 1, SNOW 2, STORM 3 and the grade 0..1.
struct LocalWeatherState { uint8_t type = 0; float grade = 0; };
/// Weather::ReGenerate for the season ((day of year - 78 + 365) / 91) % 4; false when nothing changed.
template <class Rng>
inline bool localRegenerateWeather(LocalWeatherState& w, const LocalZoneWeather& chances, uint32_t dayOfYear, Rng& rng) {
    const auto urand = [&](uint32_t lo, uint32_t hi) { return std::uniform_int_distribution<uint32_t>(lo, hi)(rng); };
    const auto norm = [&] { return std::uniform_real_distribution<float>(0.f, 1.f)(rng); };
    const uint32_t u = urand(0, 99);
    if (u < 30) return false;
    const uint32_t season = ((dayOfYear - 78 + 365) / 91) % 4;
    if (u < 60 && w.grade < 0.33333334f) { w.type = 0; w.grade = 0; }
    if (u < 60 && w.type != 0) { w.grade -= 0.33333334f; return true; }
    if (u < 90 && w.type != 0) { w.grade += 0.33333334f; return true; }
    if (w.type != 0) {
        if (w.grade < 0.33333334f) { w.grade = 0.9999f; return true; }
        if (w.grade > 0.6666667f && urand(0, 99) < 50) { w.grade -= 0.6666667f; return true; }
        w.type = 0; w.grade = 0;
    }
    const auto& c = chances.seasons[season];
    const uint32_t c1 = c.rain, c2 = c1 + c.snow, c3 = c2 + c.storm, rnd = urand(1, 100);
    w.type = rnd <= c1 ? 1 : rnd <= c2 ? 2 : rnd <= c3 ? 3 : 0;
    if (w.type == 0) w.grade = 0;
    else if (u < 90) w.grade = norm() * 0.3333f;
    else w.grade = urand(0, 99) < 50 ? norm() * 0.3333f + 0.3334f : norm() * 0.3333f + 0.6667f;
    return true;
}
}
