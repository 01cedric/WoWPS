#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

#include <glm/glm.hpp>

#include "pipeline/wmo_loader.hpp"

namespace wowee::rendering {

// MFOG, the fog a WMO lays over the world while the camera is inside it
// (wowdev WMO/v17 MFOG). Each group names up to four of the model's fogs
// (MOGP fogIds). A fog is full strength inside its smaller radius and fades
// out towards its larger one; flag 0x01 gives it an infinite radius. Positions
// and radii are in the model's own space, so the caller passes the camera
// position through the instance's inverse model matrix (scale included).
//
// The strongest of the group's fogs wins. Its end distance is `endDist` and
// it starts at `endDist * startFactor`, in color1. The underwater variant
// (endDist2 / startFactor2 / color2) is not used: inside WMO water the
// renderer's own underwater fog stays in charge.
struct WmoFogBlend {
    glm::vec3 color{0.0f};
    float start = 0.0f;
    float end = 0.0f;
    float weight = 0.0f;   // 0..1, how much of the outdoor fog it replaces
};

inline constexpr uint32_t kWmoFogInfiniteRadius = 0x01;

inline std::optional<WmoFogBlend> wmoFogAt(const std::vector<pipeline::WMOFog>& fogs,
                                           const uint8_t fogIds[4], const glm::vec3& localPos) {
    std::optional<WmoFogBlend> best;
    for (int k = 0; k < 4; ++k) {
        const uint8_t id = fogIds[k];
        if (id >= fogs.size()) continue;
        if (k > 0 && id == 0) continue;   // unused slots are zero; slot 0 may name fog 0
        const auto& fog = fogs[id];
        if (!(fog.endDist > 0.0f)) continue;
        float weight = 0.0f;
        if (fog.flags & kWmoFogInfiniteRadius) {
            weight = 1.0f;
        } else {
            const float d = glm::length(localPos - fog.position);
            const float inner = std::max(0.0f, fog.smallRadius);
            const float outer = std::max(inner, fog.largeRadius);
            if (d >= outer) continue;
            weight = (d <= inner || outer <= inner) ? 1.0f : 1.0f - (d - inner) / (outer - inner);
        }
        if (best && weight <= best->weight) continue;
        WmoFogBlend b;
        b.color = glm::vec3(fog.color1);
        b.end = fog.endDist;
        b.start = fog.endDist * glm::clamp(fog.startFactor, 0.0f, 1.0f);
        b.weight = weight;
        best = b;
    }
    return best;
}

// Blend the outdoor fog towards a WMO fog by its weight.
inline void applyWmoFog(const WmoFogBlend& fog, glm::vec3& color, float& start, float& end) {
    color = glm::mix(color, fog.color, fog.weight);
    start = glm::mix(start, fog.start, fog.weight);
    end = glm::mix(end, fog.end, fog.weight);
}

} // namespace wowee::rendering
