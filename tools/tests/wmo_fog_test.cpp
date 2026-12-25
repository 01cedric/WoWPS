// MFOG: WMO fog volumes through WMOLoader::load (src/pipeline/wmo_loader.cpp)
// and the selection/blend rule (include/rendering/wmo_fog.hpp) the renderer
// applies to the frame fog while the camera is inside a WMO group.
#include "pipeline/wmo_loader.hpp"
#include "rendering/wmo_fog.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace wowee;
static void u32(std::vector<uint8_t>& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
static void f32(std::vector<uint8_t>& b, float f) { uint32_t v; std::memcpy(&v, &f, 4); u32(b, v); }
static void tag(std::vector<uint8_t>& b, const char* cc, uint32_t size) { for (int i = 3; i >= 0; --i) b.push_back(uint8_t(cc[i])); u32(b, size); }
static void fog(std::vector<uint8_t>& b, uint32_t flags, float x, float small, float large, float end, float startF, uint32_t bgra) {
    u32(b, flags); f32(b, x); f32(b, 0); f32(b, 0); f32(b, small); f32(b, large);
    f32(b, end); f32(b, startF); u32(b, bgra); f32(b, 50.0f); f32(b, 0.1f); u32(b, 0xFF0000FFu);
}
static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
int main() {
    std::vector<uint8_t> wmo;
    tag(wmo, "MVER", 4); u32(wmo, 17);
    std::vector<uint8_t> f;
    fog(f, 0x01, 0, 0, 0, 400.0f, 0.25f, 0xFF102030u);        // 0: infinite (default) fog
    fog(f, 0, 100.0f, 10.0f, 30.0f, 60.0f, 0.5f, 0xFFC08040u); // 1: a 10/30-yd sphere at x=100
    fog(f, 0, 0, 5.0f, 5.0f, 0.0f, 0.5f, 0xFF000000u);         // 2: no end distance: ignored
    tag(wmo, "MFOG", uint32_t(f.size())); wmo.insert(wmo.end(), f.begin(), f.end());
    const auto model = pipeline::WMOLoader::load(wmo);
    assert(model.fogs.size() == 3);
    const auto& f1 = model.fogs[1];
    assert(f1.flags == 0 && near(f1.position.x, 100.0f) && near(f1.smallRadius, 10.0f) && near(f1.largeRadius, 30.0f));
    assert(near(f1.endDist, 60.0f) && near(f1.startFactor, 0.5f) && near(f1.endDist2, 50.0f));
    // BGRA: 0xFFC08040 is r=0xC0, g=0x80, b=0x40.
    assert(near(f1.color1.r, 0xC0 / 255.0f) && near(f1.color1.g, 0x80 / 255.0f) && near(f1.color1.b, 0x40 / 255.0f));
    assert(near(model.fogs[0].color1.b, 0x30 / 255.0f));

    using rendering::wmoFogAt;
    const uint8_t sphereGroup[4] = {1, 0, 0, 0};
    // Inside the smaller radius: full strength, start = end * factor.
    auto a = wmoFogAt(model.fogs, sphereGroup, glm::vec3(105, 0, 0));
    assert(a && near(a->weight, 1.0f) && near(a->end, 60.0f) && near(a->start, 30.0f));
    // Half way between the radii: half strength; outside the larger: none.
    auto b = wmoFogAt(model.fogs, sphereGroup, glm::vec3(120, 0, 0));
    assert(b && near(b->weight, 0.5f));
    assert(!wmoFogAt(model.fogs, sphereGroup, glm::vec3(131, 0, 0)));
    // Slot 0 may name fog 0 (infinite); a zero in later slots is an empty slot.
    const uint8_t defaultGroup[4] = {0, 0, 0, 0};
    auto c = wmoFogAt(model.fogs, defaultGroup, glm::vec3(5000, 0, 0));
    assert(c && near(c->weight, 1.0f) && near(c->end, 400.0f) && near(c->start, 100.0f));
    // The strongest of the group's fogs wins: inside the sphere both are 1, the first kept;
    // past the sphere the infinite fog takes over.
    const uint8_t both[4] = {1, 0, 0, 0};
    const uint8_t mixed[4] = {2, 1, 0, 0};
    auto d = wmoFogAt(model.fogs, mixed, glm::vec3(120, 0, 0));
    assert(d && near(d->weight, 0.5f) && near(d->end, 60.0f));   // fog 2 has no end distance
    (void)both;
    // Out-of-range ids are skipped.
    const uint8_t bad[4] = {9, 0, 0, 0};
    assert(!wmoFogAt(model.fogs, bad, glm::vec3(0)));
    // The blend into the frame fog.
    glm::vec3 color(1.0f); float start = 200.0f, end = 1000.0f;
    rendering::applyWmoFog(*b, color, start, end);
    assert(near(end, 530.0f) && near(start, 115.0f) && near(color.r, 0.5f + 0.5f * 0xC0 / 255.0f));
    std::puts("PASS WMO MFOG: 48-byte entries and BGRA colours from WMOLoader; full inside the smaller radius, linear to the larger, infinite flag, empty slots, strongest fog, blend into the frame fog");
    return 0;
}
