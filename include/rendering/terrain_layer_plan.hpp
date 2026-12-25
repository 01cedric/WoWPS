#pragma once
#include "rendering/terrain_alpha_cache.hpp"

namespace wowee::rendering {
// Build once, before resolving any BLPs. The only channel we discard is a
// provable constant. Each surviving mask stays next to its original material.
struct TerrainLayerPlan {
    using Cache = TerrainAlphaCache<void>;
    std::array<Cache::Mask, 3> masks;
    std::array<unsigned, 4> sources{0, 1, 2, 3};
    unsigned overlays = 0;

    void append(unsigned index, std::span<const uint8_t> bytes) {
        if (overlays >= masks.size()) return;
        auto& mask = masks[overlays];
        if (!bytes.empty()) {
            mask = Cache::normalize(bytes);
            if (std::all_of(mask.begin(), mask.end(), [](uint8_t x) { return x == 0; })) return;
            if (!Cache::opaque(mask)) {
                sources[++overlays] = index;
                return;
            }
        }
        // A missing mask is also fully opaque. It replaces the whole stack.
        sources[0] = index;
        overlays = 0;
    }
    void interleave(std::array<uint8_t, Cache::Bytes * 4>& rgba) const {
        for (size_t p = 0; p < Cache::Bytes; ++p) {
            rgba[4*p]   = masks[0][p];
            rgba[4*p+1] = masks[1][p];
            rgba[4*p+2] = overlays == 3 ? masks[2][p] : 255;
            rgba[4*p+3] = 255;
        }
    }
};
}
