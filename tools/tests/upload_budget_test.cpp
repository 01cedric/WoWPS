// Texture upload cost charged to the caches (pipeline::textureUploadBudgetBytes
// in include/pipeline/blp_loader.hpp, flag from src/pipeline/blp_loader.cpp):
// a DXT texture costs its blocks while the GPU samples BC formats, and its
// decoded RGBA8 size (with mips) when the device cannot, which is what
// uploadBLP then actually creates.
#include "pipeline/blp_loader.hpp"
#include <cassert>
#include <cstdio>
using namespace wowee::pipeline;
int main() {
    BLPImage dxt; dxt.width = 256; dxt.height = 256;
    size_t blocks = 0;
    for (int s = 256; s >= 4; s /= 2) { size_t n = size_t(s / 4) * size_t(s / 4) * 8; dxt.mipmaps.emplace_back(n); blocks += n; }
    assert(dxt.isBlockCompressed());
    assert(blockCompressionSupported());                       // default: desktop GPU
    assert(textureUploadBudgetBytes(dxt) == blocks);
    setBlockCompressionSupported(false);
    const size_t decoded = 256 * 256 * 4 + 256 * 256 * 4 / 3;
    assert(textureUploadBudgetBytes(dxt) == decoded);
    assert(textureUploadBudgetBytes(dxt) >= 7 * blocks);        // DXT1 -> RGBA8 is ~8x
    setBlockCompressionSupported(true);
    BLPImage rgba; rgba.width = 64; rgba.height = 32; rgba.data.resize(64 * 32 * 4);
    assert(!rgba.isBlockCompressed());
    assert(textureUploadBudgetBytes(rgba) == 64 * 32 * 4 + 64 * 32 * 4 / 3);
    std::puts("texture upload budget: OK");
}
