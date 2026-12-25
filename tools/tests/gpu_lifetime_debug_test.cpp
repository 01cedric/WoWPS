// 4.1500 package 2: the debug lifetime accounting behind the [GPU_LIFETIME] drain log.
// Build: g++ -std=c++20 -Iinclude tools/tests/gpu_lifetime_debug_test.cpp -o /tmp/t && /tmp/t
// (debug build: WOWEE_GPU_LIFETIME_DEBUG is on without NDEBUG).
#undef NDEBUG
#include "rendering/gpu_lifetime_debug.hpp"

#include <cassert>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace wowee::rendering;

int main() {
    static_assert(kGpuLifetimeDebug, "debug builds carry the lifetime accounting");
    auto& t = GpuLifetimeTracker::instance();

    // A zone change that releases what it made: the drain checkpoint shows no growth.
    t.resetForTest();
    for (uint64_t h = 1; h <= 4; ++h) t.bufferCreated(h);
    GpuLifetimeCheckpoint c = t.checkpoint();
    assert(c.liveBuffers == 4 && c.liveDelta == 4);
    for (uint64_t h = 1; h <= 4; ++h) assert(t.bufferReleased(h));
    c = t.checkpoint();
    assert(c.liveBuffers == 0 && c.liveDelta == -4 && c.untrackedReleases == 0);

    // A leak: one buffer per round survives; the delta stays positive at every checkpoint.
    for (uint64_t round = 0; round < 3; ++round) {
        t.bufferCreated(100 + 2 * round);
        t.bufferCreated(101 + 2 * round);
        t.bufferReleased(100 + 2 * round);
        c = t.checkpoint();
        assert(c.liveDelta == 1 && c.liveBuffers == round + 1);
    }

    // A release of a buffer createBuffer did not make (direct vmaCreateBuffer) is counted, not fatal.
    assert(!t.bufferReleased(999));
    assert(t.checkpoint().untrackedReleases == 1);
    // A null handle is ignored.
    assert(t.bufferReleased(0));

    // In-flight releases: counted outside a deferred callback, not inside one, not when idle.
    t.resetForTest();
    t.bufferCreated(7); t.bufferCreated(8); t.bufferCreated(9);
    t.framesSubmitted();
    t.bufferReleased(7);                       // immediate release while the GPU may read it
    {
        GpuLifetimeTracker::DeferredScope scope;   // runDeferredCleanup: fenced, safe
        t.bufferReleased(8);
    }
    t.deviceIdle();
    t.bufferReleased(9);                       // after vkDeviceWaitIdle: safe
    c = t.checkpoint();
    assert(c.inFlightReleases == 1 && c.liveBuffers == 0);

    // Deferred cleanup accounting and the drain invariant.
    std::vector<std::function<void()>> queues[2];
    queues[0].push_back([] {});
    queues[1].push_back([] {});
    t.deferredQueued(); t.deferredQueued();
    assert(gpuDeferredLeftAfterDrain(queues) == 2);
    for (auto& q : queues) {
        GpuLifetimeTracker::DeferredScope scope;
        for (auto& fn : q) { fn(); t.deferredRun(); }
        q.clear();
    }
    assert(gpuDeferredLeftAfterDrain(queues) == 0);
    c = t.checkpoint();
    assert(c.deferredQueued == 2 && c.deferredRun == 2);

    // 4.1504 images, samplers and descriptor pools are tracked per kind; a release of one kind
    // never clears a handle of another kind with the same value.
    t.resetForTest();
    t.created(GpuResourceKind::Image, 5);
    t.created(GpuResourceKind::Sampler, 5);
    t.created(GpuResourceKind::DescriptorPool, 6);
    c = t.checkpoint();
    assert(c.live[size_t(GpuResourceKind::Image)] == 1 && c.live[size_t(GpuResourceKind::Sampler)] == 1);
    assert(c.live[size_t(GpuResourceKind::DescriptorPool)] == 1 && c.liveBuffers == 0);
    assert(t.released(GpuResourceKind::Image, 5));
    assert(!t.released(GpuResourceKind::Image, 5));   // a second release of the image: untracked
    c = t.checkpoint();
    assert(c.live[size_t(GpuResourceKind::Image)] == 0 && c.delta[size_t(GpuResourceKind::Image)] == -1);
    assert(c.untracked[size_t(GpuResourceKind::Image)] == 1 && c.live[size_t(GpuResourceKind::Sampler)] == 1);

    // 4.1504 descriptor sets per pool: allocate, free some, reset the pool, destroy a pool with sets.
    t.descriptorSetsAllocated(6, 4);
    t.descriptorSetsFreed(6, 1);
    c = t.checkpoint();
    assert(c.live[size_t(GpuResourceKind::DescriptorSet)] == 3);
    t.descriptorPoolReset(6);                          // vkResetDescriptorPool frees every set of the pool
    c = t.checkpoint();
    assert(c.live[size_t(GpuResourceKind::DescriptorSet)] == 0 && c.delta[size_t(GpuResourceKind::DescriptorSet)] == -3);
    t.descriptorSetsAllocated(6, 2);
    t.descriptorSetsFreed(6, 3);                       // one more than the pool holds: counted as untracked
    c = t.checkpoint();
    assert(c.live[size_t(GpuResourceKind::DescriptorSet)] == 0 && c.untracked[size_t(GpuResourceKind::DescriptorSet)] == 1);
    t.descriptorSetsAllocated(6, 2);
    assert(t.released(GpuResourceKind::DescriptorPool, 6)); // destroying the pool releases its sets
    c = t.checkpoint();
    assert(c.live[size_t(GpuResourceKind::DescriptorSet)] == 0 && c.live[size_t(GpuResourceKind::DescriptorPool)] == 0);
    assert(std::string(gpuResourceKindName(GpuResourceKind::DescriptorSet)) == "descriptorSets");

    // Handle keys: pointer handles and 64-bit integer handles map to the same key space.
    int object = 0;
    assert(gpuHandleKey(&object) == static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&object)));
    assert(gpuHandleKey(uint64_t{42}) == 42);

    std::puts("PASS: GPU lifetime accounting - leak deltas, untracked and in-flight releases, deferred drain invariant");
    return 0;
}
