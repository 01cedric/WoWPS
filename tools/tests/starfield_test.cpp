// StarField (src/rendering/starfield.cpp): the generated sky and the night fade.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include <glm/glm.hpp>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define LOG_DEBUG(...) do {} while (0)

struct StarField {
    struct Star { glm::vec3 position; float brightness; float twinklePhase; float colorTemp; };
    std::vector<Star> stars;
    int starCount = 1000;
    void generateStars();
    [[nodiscard]] float getStarIntensity(float timeOfDay) const;
};

#include "starfield_source.inc"

int main() {
    StarField field;
    field.generateStars();
    assert(field.stars.size() == 1000);
    // Every star sits on the 900-yard dome, in the upper hemisphere.
    int bright = 0;
    double meanZ = 0.0;
    for (const auto& s : field.stars) {
        assert(std::fabs(glm::length(s.position) - 900.0f) < 0.05f);
        assert(s.position.z >= 0.0f);
        assert(s.brightness >= 0.14f && s.brightness <= 1.0f);
        assert(s.twinklePhase >= 0.0f && s.twinklePhase <= 6.2832f);
        assert(s.colorTemp >= 0.0f && s.colorTemp <= 1.0f);
        if (s.brightness > 0.6f) ++bright;
        meanZ += s.position.z;
    }
    // Uniform in cos(phi): the mean height of an even hemisphere is radius / 2.
    meanZ /= field.stars.size();
    assert(std::fabs(meanZ - 450.0) < 30.0);
    // Mostly faint, a few bright ones (u^2.4).
    assert(bright < 400 && bright > 100);
    // The fixed seed gives the same sky every time.
    StarField again;
    again.generateStars();
    for (size_t i = 0; i < field.stars.size(); ++i)
        assert(field.stars[i].position == again.stars[i].position);

    // Night fade: full at night, none at noon, linear and continuous at dusk and dawn.
    assert(field.getStarIntensity(23.0f) == 1.0f);
    assert(field.getStarIntensity(2.0f) == 1.0f);
    assert(field.getStarIntensity(12.0f) == 0.0f);
    assert(std::fabs(field.getStarIntensity(19.0f) - 0.5f) < 1e-6f);
    assert(std::fabs(field.getStarIntensity(5.0f) - 0.5f) < 1e-6f);
    assert(std::fabs(field.getStarIntensity(19.999f) - 1.0f) < 1e-3f);
    assert(std::fabs(field.getStarIntensity(5.999f) - 0.0f) < 1e-3f);
    std::printf("PASS starfield: 1000 stars on the 900-yard dome, mean height %.1f, %d bright, fixed sky; dusk and dawn fades continuous\n", meanZ, bright);
    return 0;
}
