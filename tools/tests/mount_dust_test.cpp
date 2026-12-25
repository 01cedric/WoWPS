// Mount dust: spawn rate by speed, the particle cap, rise, fade and expiry.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include <glm/glm.hpp>
struct MountDust {
    struct Particle { glm::vec3 position, velocity; float lifetime, maxLifetime, size, alpha; };
    static constexpr int MAX_DUST_PARTICLES = 300;
    std::vector<Particle> particles;
    float spawnAccum = 0.0f;
    void spawnDust(const glm::vec3& position, const glm::vec3& velocity, bool isMoving);
    void update(float deltaTime);
};
#include "mount_dust_source.inc"

int main() {
    MountDust d;
    // Standing still or crawling: no dust.
    d.spawnDust({0, 0, 0}, {0, 0, 0}, false);
    d.spawnDust({0, 0, 0}, {0.05f, 0, 0}, true);
    assert(d.particles.empty());
    // A mount at 14 yd/s: 14 * 8 * 0.016 = 1.792 particles per call.
    for (int i = 0; i < 10; ++i) d.spawnDust({100, 50, 20}, {14, 0, 0}, true);
    assert(d.particles.size() == 17);
    for (const auto& p : d.particles) {
        assert(std::fabs(p.position.x - 100) <= 0.3f && std::fabs(p.position.z - 20.2f) < 1e-4f);
        assert(p.velocity.z >= 1.2f && p.velocity.z <= 2.5f);
        assert(p.velocity.x < 0.0f);                // drifts back from the direction of travel
        assert(p.maxLifetime >= 0.4f && p.maxLifetime <= 0.8f && p.alpha == 1.0f);
    }
    // Rises, fades and grows; everything is gone after 0.8 s.
    const float z0 = d.particles[0].position.z, s0 = d.particles[0].size;
    d.update(0.2f);
    assert(d.particles[0].position.z > z0 && d.particles[0].size > s0 && d.particles[0].alpha < 1.0f);
    d.update(0.61f);
    assert(d.particles.empty());
    // The cap holds at a gallop.
    for (int i = 0; i < 1000; ++i) d.spawnDust({0, 0, 0}, {40, 0, 0}, true);
    assert(int(d.particles.size()) == MountDust::MAX_DUST_PARTICLES);
    // Stopping resets the accumulator.
    d.spawnDust({0, 0, 0}, {0, 0, 0}, false);
    assert(d.spawnAccum == 0.0f);
    std::printf("PASS mount dust: none standing still, 17 particles from 10 frames at 14 yd/s, rise/fade/grow, gone after 0.8 s, capped at 300\n");
    return 0;
}
