#pragma once
#include <cmath>
#include <cstdint>
#include <cstddef>
namespace wowee::rendering::pose {
template<class Sequences>
int primary(const Sequences& clips, uint32_t id) {
    int first = -1;
    for (size_t i=0;i<clips.size();++i) {
        if (clips[i].id != id) continue;
        if (clips[i].variationIndex == 0) return int(i);
        if (first < 0) first = int(i);
    }
    return first;
}
inline float wrap(float elapsed, float duration) {
    if (!(duration > 0.f) || !std::isfinite(elapsed) || elapsed < 0.f) return 0.f;
    if (elapsed < duration) return elapsed;
    elapsed -= duration;
    return elapsed < duration ? elapsed : std::fmod(elapsed, duration);
}
inline bool due(uint32_t id, uint32_t frame, uint32_t interval, bool firstPose) {
    // The renderer uses only power-of-two intervals (1, 2, 4).
    return firstPose || ((frame + id) & (interval - 1u)) == 0;
}
}
