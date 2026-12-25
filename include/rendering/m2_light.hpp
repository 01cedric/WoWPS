#pragma once

#include <optional>
#include <vector>

#include <glm/glm.hpp>

#include "pipeline/m2_loader.hpp"
#include "rendering/m2_track_sampler.hpp"

namespace wowee::rendering {

// One authored M2Light at an instance's current animation time, as the local
// light the terrain, WMO and M2 shaders read (position + radius, colour +
// intensity). Point lights only: the client's directional M2 lights belong
// to the model's own portrait/scene lighting. A light is skipped while its
// visibility key is 0, when its diffuse intensity or colour is zero, or when
// it has no attenuation end (no reach). Radius is the attenuation end,
// scaled with the instance; the shader's falloff runs from the centre to it.
struct M2LocalLight {
    glm::vec4 posRadius{0.0f};
    glm::vec4 colorIntensity{0.0f};
};

inline std::optional<M2LocalLight> evaluateM2Light(const pipeline::M2Light& light,
                                                   int sequence, float timeMs, float globalTimeMs,
                                                   const std::vector<uint32_t>& globalSequenceDurations,
                                                   const glm::mat4& modelMatrix, const glm::mat4& boneMatrix,
                                                   float instanceScale) {
    if (light.type != 1) return std::nullopt;
    const float visible = m2_track::sampleFloat(light.visibility, sequence, timeMs, globalTimeMs,
                                                globalSequenceDurations, 1.0f);
    if (visible < 0.5f) return std::nullopt;
    const float intensity = m2_track::sampleFloat(light.diffuseIntensity, sequence, timeMs, globalTimeMs,
                                                  globalSequenceDurations, 0.0f);
    const glm::vec3 color = m2_track::sampleVec3(light.diffuseColor, sequence, timeMs, globalTimeMs,
                                                 globalSequenceDurations, glm::vec3(0.0f));
    const float reach = m2_track::sampleFloat(light.attenuationEnd, sequence, timeMs, globalTimeMs,
                                              globalSequenceDurations, 0.0f);
    if (!(intensity > 0.0f) || !(reach > 0.0f) || glm::dot(color, color) <= 0.0f) return std::nullopt;
    const glm::vec3 world = glm::vec3(modelMatrix * boneMatrix * glm::vec4(light.position, 1.0f));
    M2LocalLight out;
    out.posRadius = glm::vec4(world, reach * instanceScale);
    out.colorIntensity = glm::vec4(color, intensity);
    return out;
}

} // namespace wowee::rendering
