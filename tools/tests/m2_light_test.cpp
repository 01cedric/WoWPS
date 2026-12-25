// M2Light: the authored point lights of an M2 through M2Loader::load
// (src/pipeline/m2_loader.cpp, WotLK 156-byte records with seven tracks) and
// evaluateM2Light (include/rendering/m2_light.hpp), which M2Renderer::
// gatherLocalLights feeds to the local-light list every lit shader reads.
#include "pipeline/m2_loader.hpp"
#include "rendering/m2_light.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>
using namespace wowee;
using Bytes = std::vector<uint8_t>;
static void set32(Bytes& b, size_t at, uint32_t v) { std::memcpy(&b[at], &v, 4); }
static size_t append(Bytes& b, const void* p, size_t n) { size_t at = b.size(); b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); return at; }
static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

// One single-sequence track: times + values, written as the array-of-arrays layout.
struct Track { uint16_t interp; std::vector<uint32_t> t; Bytes values; };
static void writeTrack(Bytes& f, size_t at, const Track& tr) {
    uint16_t interp = tr.interp; int16_t gs = -1;
    std::memcpy(&f[at], &interp, 2); std::memcpy(&f[at + 2], &gs, 2);
    if (tr.t.empty()) return;
    const size_t times = append(f, tr.t.data(), tr.t.size() * 4);
    const size_t vals = append(f, tr.values.data(), tr.values.size());
    uint32_t th[2] = {uint32_t(tr.t.size()), uint32_t(times)}, kh[2] = {uint32_t(tr.t.size()), uint32_t(vals)};
    const size_t tHdr = append(f, th, 8), kHdr = append(f, kh, 8);
    set32(f, at + 4, 1); set32(f, at + 8, uint32_t(tHdr)); set32(f, at + 12, 1); set32(f, at + 16, uint32_t(kHdr));
}
template <class T> static Bytes vals(std::initializer_list<T> v) { Bytes b(v.size() * sizeof(T)); std::memcpy(b.data(), std::data(v), b.size()); return b; }

int main() {
    Bytes f(0x200, 0);
    std::memcpy(f.data(), "MD20", 4); set32(f, 4, 264);
    // Two lights: a point light on no bone, and a directional one (skipped by the evaluator).
    const size_t ofsLights = f.size(); f.resize(f.size() + 2 * 156, 0);
    set32(f, 0x108, 2); set32(f, 0x10C, uint32_t(ofsLights));
    for (int li = 0; li < 2; ++li) {
        const size_t L = ofsLights + li * 156;
        uint16_t type = li == 0 ? 1 : 0; int16_t bone = -1; float pos[3] = {1.0f, 2.0f, 3.0f};
        std::memcpy(&f[L], &type, 2); std::memcpy(&f[L + 2], &bone, 2); std::memcpy(&f[L + 4], pos, 12);
        writeTrack(f, L + 16 + 2 * 20, {1, {0, 1000}, vals<float>({1, 0.5f, 0, 0, 0, 1})});   // diffuse colour
        writeTrack(f, L + 16 + 3 * 20, {1, {0}, vals<float>({2.0f})});                       // diffuse intensity
        writeTrack(f, L + 16 + 5 * 20, {1, {0}, vals<float>({8.0f})});                       // attenuation end
        writeTrack(f, L + 16 + 6 * 20, {0, {0, 500}, vals<uint8_t>({1, 0})});                // visible, then not
    }
    const auto model = pipeline::M2Loader::load(f);
    assert(model.lights.size() == 2);
    const auto& l = model.lights[0];
    assert(l.type == 1 && l.bone == -1 && near(l.position.z, 3.0f));
    assert(l.diffuseColor.sequences.size() == 1 && l.diffuseColor.sequences[0].vec3Values.size() == 2);
    assert(l.visibility.sequences[0].floatValues.size() == 2 && l.visibility.sequences[0].floatValues[0] == 1.0f);

    const std::vector<uint32_t> noGlobal;
    const glm::mat4 world = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(100, 200, 10)), glm::vec3(2.0f));
    // At 250 ms: visible, colour a quarter of the way to blue, radius 8 x scale 2, position through the model matrix.
    auto a = rendering::evaluateM2Light(l, 0, 250.0f, 0.0f, noGlobal, world, glm::mat4(1.0f), 2.0f);
    assert(a && near(a->posRadius.x, 102.0f) && near(a->posRadius.y, 204.0f) && near(a->posRadius.z, 16.0f));
    assert(near(a->posRadius.w, 16.0f) && near(a->colorIntensity.w, 2.0f));
    assert(near(a->colorIntensity.r, 0.75f) && near(a->colorIntensity.g, 0.375f) && near(a->colorIntensity.b, 0.25f));
    // A bone moves it.
    auto b = rendering::evaluateM2Light(l, 0, 250.0f, 0.0f, noGlobal, glm::mat4(1.0f),
                                        glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 5)), 1.0f);
    assert(b && near(b->posRadius.z, 8.0f) && near(b->posRadius.w, 8.0f));
    // From 500 ms its visibility key is 0: no light.
    assert(!rendering::evaluateM2Light(l, 0, 700.0f, 0.0f, noGlobal, world, glm::mat4(1.0f), 2.0f));
    // Directional lights are not local lights.
    assert(!rendering::evaluateM2Light(model.lights[1], 0, 250.0f, 0.0f, noGlobal, world, glm::mat4(1.0f), 2.0f));
    // No attenuation end: no reach, no light.
    pipeline::M2Light dark = l; dark.attenuationEnd = {};
    assert(!rendering::evaluateM2Light(dark, 0, 250.0f, 0.0f, noGlobal, world, glm::mat4(1.0f), 2.0f));
    // The renderer uses it and lets authored lights replace the name-based guesses.
    std::ifstream src("src/rendering/m2_renderer.cpp"); std::stringstream ss; ss << src.rdbuf();
    assert(ss.str().find("evaluateM2Light(light, instance.currentSequenceIndex") != std::string::npos);
    assert(ss.str().find("if (authored) continue;") != std::string::npos);
    std::puts("PASS M2Light: 156-byte WotLK records and their tracks from M2Loader; point light animated colour, intensity, reach x scale, bone and model transform, visibility key, directional and reachless skipped");
    return 0;
}
