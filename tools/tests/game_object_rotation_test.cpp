// P16 placementEulerFromRotation: a tilted instance game object (gameobject.rotation0-3, AzerothCore
// GameObject::m_localRotation) drawn by its whole quaternion through placementModelMatrix's X, Y, Z angles.
#include "rendering/placement_transform.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

using namespace wowee::rendering;

namespace {
float maxDiff(const glm::mat4& a, const glm::mat4& b) {
    float d = 0;
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) d = std::max(d, std::abs(a[c][r] - b[c][r]));
    return d;
}
// The quaternion's rotation, then the model family's facing about its own Z.
glm::mat4 expected(float x, float y, float z, float w, float offset) {
    return glm::mat4_cast(glm::normalize(glm::quat(w, x, y, z))) * glm::rotate(glm::mat4(1.0f), offset, glm::vec3(0, 0, 1));
}
void check(float x, float y, float z, float w, float offset) {
    const glm::vec3 e = placementEulerFromRotation(x, y, z, w, offset);
    const float d = maxDiff(placementModelMatrix(glm::vec3(0), e, 1.0f), expected(x, y, z, w, offset));
    if (d > 2e-4f) {
        std::printf("rotation (%g %g %g %g) offset %g: diff %g\n", x, y, z, w, offset, d);
        assert(false);
    }
}
}  // namespace

int main() {
    const float offsets[] = {0.0f, -1.57079632679f};
    // A yaw-only quaternion (rotation2 = sin(o/2), rotation3 = cos(o/2)) is the yaw the spawner drew before.
    for (float o : {0.0f, 0.5f, 2.0f, -2.8f, 3.1f}) {
        const glm::vec3 e = placementEulerFromRotation(0, 0, std::sin(o / 2), std::cos(o / 2), 0.0f);
        assert(std::abs(e.x) < 1e-5f && std::abs(e.y) < 1e-5f);
        assert(std::abs(std::remainder(e.z - o, 6.28318530718f)) < 1e-4f);
        for (float off : offsets) check(0, 0, std::sin(o / 2), std::cos(o / 2), off);
    }
    // The refused spawns' kinds of tilt: the Uldaman seats (3 degrees), the Stratholme signs (5 - 25), the
    // Shadowfang Keep levers (90: pitch +-90 is the gimbal case) - and random quaternions.
    const float s45 = std::sqrt(0.5f);
    check(s45, 0, 0, s45, 0.0f);
    check(0, s45, 0, s45, 0.0f);
    check(0, -s45, 0, s45, -1.57079632679f);
    check(0.5f, 0.5f, 0.5f, 0.5f, 0.0f);
    check(0.0261f, 0.0f, 0.7f, 0.7135f, 0.0f);
    std::mt19937 rng(1636);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    for (int i = 0; i < 2000; ++i) {
        const float x = u(rng), y = u(rng), z = u(rng), w = u(rng);
        if (x * x + y * y + z * z + w * w < 1e-3f) continue;
        for (float off : offsets) check(x, y, z, w, off);
    }
    // No quaternion (all zero): the offset alone, as a yaw of 0.
    const glm::vec3 none = placementEulerFromRotation(0, 0, 0, 0, 0.25f);
    assert(none.x == 0 && none.y == 0 && none.z == 0.25f);
    std::puts("game_object_rotation_test: ok");
    return 0;
}
