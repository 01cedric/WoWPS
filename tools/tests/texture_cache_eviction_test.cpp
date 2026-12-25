// 4.1617 package 2: budget-pressure eviction policy of the M2/WMO texture caches.
// Build: g++ -std=c++20 -Iinclude tools/tests/texture_cache_eviction_test.cpp -o /tmp/t && /tmp/t
#include "rendering/texture_cache_eviction.hpp"

#include <cassert>
#include <cstdio>

using namespace wowee::rendering;

int main() {
    // Fits without eviction: nothing chosen.
    {
        auto p = selectTextureEvictions({{0, 1, 10, false}}, 50, 100, 40, UINT64_MAX);
        assert(p.fits && p.slots.empty() && p.freedBytes == 0);
    }
    // Oldest orphan first; stop once the new texture fits.
    {
        std::vector<TextureEvictionCandidate> c = {
            {0, 5, 30, false}, {1, 2, 30, false}, {2, 9, 30, false}, {3, 1, 30, true}};
        auto p = selectTextureEvictions(c, 120, 120, 30, UINT64_MAX);
        assert(p.fits && p.slots.size() == 1 && p.slots[0] == 1 && p.freedBytes == 30);
        p = selectTextureEvictions(c, 120, 120, 50, UINT64_MAX);
        assert(p.fits && p.slots.size() == 2 && p.slots[0] == 1 && p.slots[1] == 0);
    }
    // Referenced textures are never chosen, even when the oldest.
    {
        auto p = selectTextureEvictions({{0, 1, 80, true}, {1, 2, 10, false}}, 90, 90, 20, UINT64_MAX);
        assert(!p.fits && p.slots.size() == 1 && p.slots[0] == 1);   // orphans still released
    }
    // Textures used by the load in progress (lastUse above the floor) are protected.
    {
        auto p = selectTextureEvictions({{0, 7, 50, false}, {1, 3, 50, false}}, 100, 100, 40, 5);
        assert(p.fits && p.slots.size() == 1 && p.slots[0] == 1);
        p = selectTextureEvictions({{0, 7, 50, false}, {1, 6, 50, false}}, 100, 100, 40, 5);
        assert(!p.fits && p.slots.empty());
    }
    // A texture larger than the whole budget never fits: evict nothing for it.
    {
        auto p = selectTextureEvictions({{0, 1, 10, false}}, 10, 100, 200, UINT64_MAX);
        assert(!p.fits && p.slots.empty());
    }
    // Ties on lastUse are broken by slot, so the choice is deterministic.
    {
        auto p = selectTextureEvictions({{4, 1, 10, false}, {2, 1, 10, false}}, 100, 100, 10, UINT64_MAX);
        assert(p.fits && p.slots.size() == 1 && p.slots[0] == 2);
    }
    std::puts("texture cache eviction tests passed");
    return 0;
}
