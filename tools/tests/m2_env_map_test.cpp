// Sphere environment mapping on M2 batches: the texture coordinate combo table
// (tex_unit_lookup_table) through M2Loader::load, its resolution to the
// shaders' texCoordSet (include/rendering/texture_coord_set.hpp), and the
// sphere-map UV m2.vert computes for texCoordSet 2, run here on the CPU.
#include "pipeline/m2_loader.hpp"
#include "rendering/texture_coord_set.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
using namespace wowee;
static bool near(float a, float b, float e = 1e-4f) { return std::fabs(a - b) < e; }
// The m2.vert expression, verbatim in glm.
static glm::vec2 sphereUV(const glm::mat4& view, glm::vec3 normal, glm::vec4 worldPos) {
    glm::vec3 viewNormal = glm::normalize(glm::mat3(view) * normal);
    glm::vec3 viewDir = glm::normalize(glm::vec3(view * worldPos));
    glm::vec3 r = glm::reflect(viewDir, viewNormal);
    float m = 2.0f * std::sqrt(r.x * r.x + r.y * r.y + (r.z + 1.0f) * (r.z + 1.0f));
    return glm::vec2(r.x, r.y) / std::max(m, 1e-4f) + 0.5f;
}
int main() {
    // Loader: the table at header nTexUnits/ofsTexUnits (0x88/0x8C in the WotLK header), signed.
    std::vector<uint8_t> f(0x200, 0);
    std::memcpy(f.data(), "MD20", 4); uint32_t v = 264; std::memcpy(&f[4], &v, 4);
    const int16_t table[3] = {0, -1, 1};
    const uint32_t ofs = uint32_t(f.size()); f.insert(f.end(), (const uint8_t*)table, (const uint8_t*)table + 6);
    uint32_t n = 3; std::memcpy(&f[0x88], &n, 4); std::memcpy(&f[0x8C], &ofs, 4);
    const auto model = pipeline::M2Loader::load(f);
    assert(model.textureCoordLookup.size() == 3 && model.textureCoordLookup[1] == -1 && model.textureCoordLookup[2] == 1);
    // Resolution: -1 sphere map, 1 the second UV set, 0 / out of range / unknown the first.
    using rendering::resolveTexCoordSet;
    assert(resolveTexCoordSet(model.textureCoordLookup, 0) == 0);
    assert(resolveTexCoordSet(model.textureCoordLookup, 1) == rendering::kTexCoordSetSphereMap);
    assert(resolveTexCoordSet(model.textureCoordLookup, 2) == 1);
    assert(resolveTexCoordSet(model.textureCoordLookup, 9) == 0);
    assert(resolveTexCoordSet({}, 0) == 0);
    assert(resolveTexCoordSet(std::vector<int16_t>{7}, 0) == 0);
    // Sphere map: a surface facing the camera head-on samples the centre; tilting it
    // moves the sample towards the rim, symmetric left and right, always inside 0..1.
    const glm::mat4 view = glm::lookAt(glm::vec3(0, -10, 0), glm::vec3(0), glm::vec3(0, 0, 1));
    const glm::vec2 c = sphereUV(view, glm::vec3(0, -1, 0), glm::vec4(0, 0, 0, 1));
    assert(near(c.x, 0.5f) && near(c.y, 0.5f));
    const glm::vec2 l = sphereUV(view, glm::normalize(glm::vec3(-0.5f, -1, 0)), glm::vec4(0, 0, 0, 1));
    const glm::vec2 r = sphereUV(view, glm::normalize(glm::vec3(0.5f, -1, 0)), glm::vec4(0, 0, 0, 1));
    assert(near(l.x + r.x, 1.0f) && near(l.y, r.y) && std::fabs(r.x - 0.5f) > 0.1f);
    for (float a = -1.5f; a <= 1.5f; a += 0.1f) {
        const glm::vec2 uv = sphereUV(view, glm::normalize(glm::vec3(std::sin(a), -std::cos(a), 0.3f)), glm::vec4(1, 0, 2, 1));
        assert(uv.x >= 0.0f && uv.x <= 1.0f && uv.y >= 0.0f && uv.y <= 1.0f);
    }
    // The shader carries exactly this expression, and the renderer hands it the resolved set.
    auto read = [](const char* p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); };
    const std::string vs = read("assets/shaders/m2.vert.glsl"), cpp = read("src/rendering/m2_renderer.cpp");
    assert(vs.find("if (push.texCoordSet == 2)") != std::string::npos);
    assert(vs.find("float m = 2.0 * sqrt(r.x * r.x + r.y * r.y + (r.z + 1.0) * (r.z + 1.0));") != std::string::npos);
    assert(cpp.find("resolveTexCoordSet(model.textureCoordLookup, batch.textureUnit)") != std::string::npos);
    std::puts("PASS M2 sphere environment maps: tex_unit_lookup read signed, -1 -> sphere map / 1 -> UV2 / else UV1, view-space reflection UV centred and bounded");
    return 0;
}
