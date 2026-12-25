#pragma once
#include <cmath>
#include <optional>
#include <algorithm>

namespace wowee::rendering {
struct FootSweep {
    float from, to;
    std::optional<float> hit;
    void test(std::optional<float> z, float normal, float slopeLimit) {
        if (!z || !std::isfinite(*z) || !(normal>=slopeLimit) || !std::isfinite(normal)) return;
        if (to<=from && *z<=from+0.04f && *z>=to-0.04f && (!hit || *z>*hit)) hit=z;
    }
};

// A crack has support on both sides of the same foot. A ledge has only one.
inline std::optional<float> bridgeFootSeam(float z,std::optional<float> a,std::optional<float> b) {
    if (!a || !b || !(std::abs(*a-z)<=0.30f && std::abs(*b-z)<=0.30f &&
                       std::abs(*a-*b)<=0.30f)) return {};
    return (*a+*b)*0.5f;
}
}
