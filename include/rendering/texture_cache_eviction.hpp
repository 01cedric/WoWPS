#pragma once
// package 2: budget-pressure eviction for the streamed M2 and WMO
// texture caches.
//
// Before this, a full cache rejected every new texture (the model drew the
// white fallback) even when most of the budget was held by textures no live
// model referenced any more; those orphans were only released by the periodic
// cleanup, seconds later. selectTextureEvictions picks the orphans to release
// first, least recently used first, until the new texture fits.
//
// Rules (shared by both renderers, tested in tools/tests/texture_cache_eviction_test.cpp):
//  - a referenced texture is never chosen (a model, a loading model, or a
//    pending normal-map job still holds it);
//  - a texture whose lastUse is above protectAbove is never chosen: the
//    renderer raises protectAbove at the start of a model load, so textures
//    the current load has already fetched - not yet reachable from any model -
//    survive until the model is committed;
//  - oldest lastUse first; stop as soon as the freed bytes cover the need;
//  - if the orphans cannot cover the need, all eligible orphans are still
//    returned (releasing an orphan is always safe - the periodic cleanup does
//    the same) and the caller rejects the new texture as before.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace wowee::rendering {

struct TextureEvictionCandidate {
    size_t slot = 0;          // caller's index for the entry
    uint64_t lastUse = 0;
    size_t bytes = 0;
    bool referenced = false;
};

struct TextureEvictionPlan {
    std::vector<size_t> slots;   // in eviction order
    size_t freedBytes = 0;
    bool fits = false;           // freed + free space covers the need
};

// usedBytes/budgetBytes describe the cache before eviction; needBytes is the
// size of the texture that wants to enter.
inline TextureEvictionPlan selectTextureEvictions(std::vector<TextureEvictionCandidate> candidates,
                                                  size_t usedBytes, size_t budgetBytes,
                                                  size_t needBytes, uint64_t protectAbove) {
    TextureEvictionPlan plan;
    const auto fitsWith = [&](size_t freed) {
        const size_t used = usedBytes - std::min(usedBytes, freed);
        return needBytes <= budgetBytes && used <= budgetBytes - needBytes;
    };
    if (fitsWith(0)) { plan.fits = true; return plan; }
    if (needBytes > budgetBytes) return plan;   // can never fit; evict nothing
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                    [&](const TextureEvictionCandidate& c) {
                                        return c.referenced || c.lastUse > protectAbove;
                                    }),
                     candidates.end());
    std::sort(candidates.begin(), candidates.end(),
              [](const TextureEvictionCandidate& a, const TextureEvictionCandidate& b) {
                  return a.lastUse != b.lastUse ? a.lastUse < b.lastUse : a.slot < b.slot;
              });
    for (const auto& c : candidates) {
        plan.slots.push_back(c.slot);
        plan.freedBytes += c.bytes;
        if (fitsWith(plan.freedBytes)) { plan.fits = true; break; }
    }
    return plan;
}

} // namespace wowee::rendering
