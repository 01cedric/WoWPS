// MCCV vertex shading and MCSH baked shadows: a synthetic MCNK through
// ADTLoader::load (src/pipeline/adt_loader.cpp) and TerrainMeshGenerator
// (src/pipeline/terrain_mesh.cpp), and the vertex layout the shader reads.
#include "pipeline/adt_loader.hpp"
#include "pipeline/terrain_mesh.hpp"
#include "rendering/terrain_vertex.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>
using namespace wowee;
using namespace wowee::pipeline;

static void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) { std::memcpy(&b[at], &v, 4); }
static void tag(std::vector<uint8_t>& b, const char* fourcc, uint32_t size) {  // file order: reversed
    for (int i = 3; i >= 0; --i) b.push_back(uint8_t(fourcc[i]));
    for (int i = 0; i < 4; ++i) b.push_back(uint8_t(size >> (8 * i)));
}

// One MCNK: 128-byte header, MCVT, MCNR, then optional MCSH and MCCV sub-chunks.
static std::vector<uint8_t> mcnk(uint32_t flags, bool withShadow, bool withColor, int index) {
    std::vector<uint8_t> c(128, 0);
    put32(c, 0, flags); put32(c, 4, uint32_t(index % 16)); put32(c, 8, uint32_t(index / 16));
    put32(c, 20, uint32_t(c.size())); tag(c, "MCVT", 580); c.resize(c.size() + 580, 0);
    put32(c, 24, uint32_t(c.size())); tag(c, "MCNR", 448);
    for (int i = 0; i < 145; ++i) { c.push_back(0); c.push_back(0); c.push_back(127); }
    c.resize(c.size() + 13, 0);
    if (withShadow) {
        put32(c, 0x2C, uint32_t(c.size())); put32(c, 0x30, 512 + 8);
        tag(c, "MCSH", 512);
        std::vector<uint8_t> bits(512, 0);
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x)
            if (x >= 20 && x < 40 && y >= 10 && y < 30) bits[y * 8 + x / 8] |= uint8_t(1u << (x % 8));
        bits[62 * 8 + 62 / 8] |= uint8_t(1u << (62 % 8));   // (62,62): copied to the 63rd row/col unless 0x8000
        c.insert(c.end(), bits.begin(), bits.end());
    }
    if (withColor) {
        put32(c, 0x74, uint32_t(c.size())); tag(c, "MCCV", 580);
        for (int i = 0; i < 145; ++i) { c.push_back(uint8_t(10 + i % 7)); c.push_back(uint8_t(127)); c.push_back(uint8_t(200)); c.push_back(255); }
    }
    return c;
}

int main() {
    std::vector<uint8_t> adt;
    tag(adt, "MVER", 4); adt.push_back(18); adt.push_back(0); adt.push_back(0); adt.push_back(0);
    for (int i = 0; i < 256; ++i) {
        uint32_t flags = 0; bool sh = false, col = false;
        if (i == 0) { flags = 0x1 | 0x40; sh = col = true; }           // both, 63x63 shadow
        if (i == 1) { flags = 0x1 | 0x8000; sh = true; }                 // 64x64 shadow
        if (i == 2) { flags = 0; sh = col = true; }                      // data present, flags clear: ignored
        auto c = mcnk(flags, sh, col, i);
        tag(adt, "MCNK", uint32_t(c.size())); adt.insert(adt.end(), c.begin(), c.end());
    }
    const ADTTerrain t = ADTLoader::load(adt);
    assert(t.isLoaded());
    const auto& c0 = t.chunks[0]; const auto& c1 = t.chunks[1]; const auto& c2 = t.chunks[2];
    // MCSH: bits LSB first, 255 = shadow; the 63x63 fix copies row/col 62 to 63.
    assert(c0.shadowMap.size() == 4096);
    assert(c0.shadowMap[15 * 64 + 25] == 255 && c0.shadowMap[15 * 64 + 45] == 0 && c0.shadowMap[5 * 64 + 25] == 0);
    assert(c0.shadowMap[62 * 64 + 62] == 255 && c0.shadowMap[63 * 64 + 62] == 255 && c0.shadowMap[62 * 64 + 63] == 255);
    assert(c1.shadowMap[62 * 64 + 62] == 255 && c1.shadowMap[63 * 64 + 62] == 0 && c1.shadowMap[62 * 64 + 63] == 0);
    assert(c2.shadowMap.empty() && !c2.hasVertexColors);
    // MCCV: stored B, G, R, A.
    assert(c0.hasVertexColors && !c1.hasVertexColors);
    assert(c0.vertexColors[0] == 10 && c0.vertexColors[1] == 127 && c0.vertexColors[2] == 200);

    const TerrainMesh mesh = TerrainMeshGenerator::generate(t);
    const auto& m0 = mesh.chunks[0]; const auto& m1 = mesh.chunks[1];
    assert(m0.vertices.size() == 145 && m0.shadowData == c0.shadowMap && m1.shadowData == c1.shadowMap);
    for (int i = 0; i < 145; ++i) {   // rearranged to R, G, B in MCVT order
        assert(m0.vertices[i].color[0] == 200 && m0.vertices[i].color[1] == 127 && m0.vertices[i].color[2] == uint8_t(10 + i % 7));
        assert(m1.vertices[i].color[0] == 127 && m1.vertices[i].color[1] == 127 && m1.vertices[i].color[2] == 127);  // neutral
    }
    // The colour lives in the former padding: 44-byte vertex, read as one UNORM vec4 at location 4.
    static_assert(sizeof(TerrainVertex) == 44);
    const auto& a = rendering::kTerrainVertexAttributes[4];
    assert(a.location == 4 && a.componentCount == 4 && a.unorm8 && a.offset == offsetof(TerrainVertex, color));
    assert(offsetof(TerrainVertex, chunkIndex) == a.offset + 3);
    // ... which the shaders declare: aColor at location 4, the baked shadow at set 1 binding 8.
    auto read = [](const char* p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); };
    const std::string vs = read("assets/shaders/terrain.vert.glsl"), fs = read("assets/shaders/terrain.frag.glsl");
    assert(vs.find("layout(location = 4) in vec4 aColor") != std::string::npos);
    assert(vs.find("aColor.rgb * (255.0 / 127.0)") != std::string::npos);
    assert(fs.find("layout(set = 1, binding = 8) uniform sampler2D uBakedShadow") != std::string::npos);
    assert(fs.find("finalColor.rgb *= VertexShade") != std::string::npos);
    std::puts("PASS terrain MCCV vertex shading (BGRA -> RGB, neutral 127, 44-byte vertex) and MCSH baked shadow (LSB-first bits, 63x63 fix unless 0x8000, flags gate both)");
    return 0;
}
