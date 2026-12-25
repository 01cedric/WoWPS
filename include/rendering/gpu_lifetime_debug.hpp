#pragma once

// package 2 runtime proof: debug-build accounting of GPU resource lifetime.
//
// What it records (only when WOWEE_GPU_LIFETIME_DEBUG is on - by default in builds
// without NDEBUG; release builds compile every hook to nothing):
//  - buffers made by createBuffer() and released through destroy()/destroyBuffer(),
//    so each drain checkpoint (zone change, character switch, logout, shutdown) logs
//    the live count and its change since the previous checkpoint - a count that
//    only grows across repeated zone changes is a leak;
//  - deferred cleanup callbacks queued and run, and the invariant that a drain
//    leaves every frame slot's queue empty (asserted);
//  - releases made while frames are in flight outside a deferred callback: the
//    shape of a use-after-free (the GPU may still read the handle). The audit of
//    found only safe cases of this shape (fresh-allocation failure paths,
//    slot-fenced buffers), so it is counted and logged with the first few call
//    stages, not asserted.
//
// every kind the renderers allocate is tracked: buffers and images (the
// createBuffer/createImage helpers and every direct vmaCreateBuffer/vmaCreateImage,
// routed through the tracked* wrappers in vk_utils.hpp), samplers, descriptor pools,
// and descriptor sets counted per pool (vkResetDescriptorPool and the pool's
// destruction release all of a pool's sets at once, as Vulkan does).
// Limits: a resource made outside src/rendering (src/ui's glue scene) is not
// routed through the wrappers, so its release still counts as "untracked" rather
// than as a leak or a double free.

#include <cstdint>
#include <cstddef>
#include <type_traits>

#if !defined(WOWEE_GPU_LIFETIME_DEBUG) && !defined(NDEBUG)
#define WOWEE_GPU_LIFETIME_DEBUG 1
#endif

#if defined(WOWEE_GPU_LIFETIME_DEBUG) && WOWEE_GPU_LIFETIME_DEBUG
#include <atomic>
#include <mutex>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#endif

namespace wowee::rendering {

// A Vulkan non-dispatchable handle as a 64-bit key: a pointer type on 64-bit
// platforms, uint64_t where VK_USE_64_BIT_PTR_DEFINES is off.
template <typename Handle>
inline uint64_t gpuHandleKey(Handle handle) {
    if constexpr (std::is_pointer_v<Handle>) return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(handle));
    else return static_cast<uint64_t>(handle);
}

// the tracked resource kinds.
enum class GpuResourceKind : uint8_t { Buffer = 0, Image, Sampler, DescriptorPool, DescriptorSet, Count };
inline constexpr size_t kGpuResourceKinds = static_cast<size_t>(GpuResourceKind::Count);
inline const char* gpuResourceKindName(GpuResourceKind kind) {
    switch (kind) {
        case GpuResourceKind::Buffer: return "buffers";
        case GpuResourceKind::Image: return "images";
        case GpuResourceKind::Sampler: return "samplers";
        case GpuResourceKind::DescriptorPool: return "descriptorPools";
        case GpuResourceKind::DescriptorSet: return "descriptorSets";
        default: return "unknown";
    }
}

struct GpuLifetimeCheckpoint {
    // per kind (index GpuResourceKind): live count, change since the previous
    // checkpoint, releases of handles the tracker never saw created.
    uint64_t live[kGpuResourceKinds] = {};
    int64_t delta[kGpuResourceKinds] = {};
    uint64_t untracked[kGpuResourceKinds] = {};
    uint64_t liveBuffers = 0;
    int64_t liveDelta = 0;          // change since the previous checkpoint
    uint64_t untrackedReleases = 0; // releases of buffers not made by createBuffer
    uint64_t deferredQueued = 0;
    uint64_t deferredRun = 0;
    uint64_t inFlightReleases = 0;  // released while frames were in flight, outside deferred cleanup
};

#if defined(WOWEE_GPU_LIFETIME_DEBUG) && WOWEE_GPU_LIFETIME_DEBUG

class GpuLifetimeTracker {
public:
    static GpuLifetimeTracker& instance() {
        static GpuLifetimeTracker tracker;
        return tracker;
    }

    void bufferCreated(uint64_t handle) { created(GpuResourceKind::Buffer, handle); }
    // Returns false for a release of a buffer that createBuffer did not make.
    bool bufferReleased(uint64_t handle) { return released(GpuResourceKind::Buffer, handle); }

    // the generic form (buffers, images, samplers, descriptor pools).
    void created(GpuResourceKind kind, uint64_t handle) {
        if (!handle || kind == GpuResourceKind::DescriptorSet) return;
        std::lock_guard<std::mutex> lock(mutex_);
        handles_[index(kind)].insert(handle);
    }
    bool released(GpuResourceKind kind, uint64_t handle) {
        if (!handle || kind == GpuResourceKind::DescriptorSet) return true;
        noteInFlightRelease();
        std::lock_guard<std::mutex> lock(mutex_);
        if (kind == GpuResourceKind::DescriptorPool) poolSets_.erase(handle); // its sets go with it
        if (handles_[index(kind)].erase(handle)) return true;
        ++untracked_[index(kind)];
        return false;
    }
    // descriptor sets, counted per pool.
    void descriptorSetsAllocated(uint64_t pool, uint32_t count) {
        if (!pool || !count) return;
        std::lock_guard<std::mutex> lock(mutex_);
        poolSets_[pool] += count;
    }
    void descriptorSetsFreed(uint64_t pool, uint32_t count) {
        if (!pool || !count) return;
        noteInFlightRelease();
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = poolSets_.find(pool);
        const uint64_t have = it == poolSets_.end() ? 0 : it->second;
        if (count > have) untracked_[index(GpuResourceKind::DescriptorSet)] += count - have;
        if (it != poolSets_.end()) { it->second -= std::min<uint64_t>(have, count); if (!it->second) poolSets_.erase(it); }
    }
    void descriptorPoolReset(uint64_t pool) {
        if (!pool) return;
        std::lock_guard<std::mutex> lock(mutex_);
        poolSets_.erase(pool);
    }

    void deferredQueued() { deferredQueued_.fetch_add(1, std::memory_order_relaxed); }
    void deferredRun() { deferredRun_.fetch_add(1, std::memory_order_relaxed); }
    // Scope marker for a deferred cleanup callback (thread-local nesting depth).
    struct DeferredScope {
        DeferredScope() { ++deferredDepth(); }
        ~DeferredScope() { --deferredDepth(); }
        DeferredScope(const DeferredScope&) = delete;
        DeferredScope& operator=(const DeferredScope&) = delete;
    };

    void framesSubmitted() { framesInFlight_.store(true, std::memory_order_relaxed); }
    void deviceIdle() { framesInFlight_.store(false, std::memory_order_relaxed); }
    bool framesInFlight() const { return framesInFlight_.load(std::memory_order_relaxed); }

    GpuLifetimeCheckpoint checkpoint() {
        std::lock_guard<std::mutex> lock(mutex_);
        GpuLifetimeCheckpoint c;
        for (size_t k = 0; k < kGpuResourceKinds; ++k) {
            if (k == index(GpuResourceKind::DescriptorSet)) {
                uint64_t sets = 0;
                for (const auto& [pool, count] : poolSets_) sets += count;
                c.live[k] = sets;
            } else {
                c.live[k] = handles_[k].size();
            }
            c.delta[k] = static_cast<int64_t>(c.live[k]) - static_cast<int64_t>(lastLive_[k]);
            lastLive_[k] = c.live[k];
            c.untracked[k] = untracked_[k];
        }
        c.liveBuffers = c.live[0];
        c.liveDelta = c.delta[0];
        c.untrackedReleases = c.untracked[0];
        c.deferredQueued = deferredQueued_.load(std::memory_order_relaxed);
        c.deferredRun = deferredRun_.load(std::memory_order_relaxed);
        c.inFlightReleases = inFlightReleases_.load(std::memory_order_relaxed);
        return c;
    }

    // Test hook: forget everything (a fresh tracker per test case).
    void resetForTest() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& set : handles_) set.clear();
        poolSets_.clear();
        for (auto& v : lastLive_) v = 0;
        for (auto& v : untracked_) v = 0;
        deferredQueued_ = 0;
        deferredRun_ = 0;
        inFlightReleases_ = 0;
        framesInFlight_ = false;
    }

private:
    static constexpr size_t index(GpuResourceKind kind) { return static_cast<size_t>(kind); }
    void noteInFlightRelease() {
        if (framesInFlight_.load(std::memory_order_relaxed) && deferredDepth() == 0)
            inFlightReleases_.fetch_add(1, std::memory_order_relaxed);
    }
    static int& deferredDepth() {
        thread_local int depth = 0;
        return depth;
    }
    std::mutex mutex_;
    std::unordered_set<uint64_t> handles_[kGpuResourceKinds];
    std::unordered_map<uint64_t, uint64_t> poolSets_; // descriptor pool -> live sets
    uint64_t lastLive_[kGpuResourceKinds] = {};
    uint64_t untracked_[kGpuResourceKinds] = {};
    std::atomic<uint64_t> deferredQueued_{0}, deferredRun_{0}, inFlightReleases_{0};
    std::atomic<bool> framesInFlight_{false};
};

inline constexpr bool kGpuLifetimeDebug = true;
#define WOWEE_GPU_LIFETIME(call) ::wowee::rendering::GpuLifetimeTracker::instance().call
#define WOWEE_GPU_DEFERRED_SCOPE() ::wowee::rendering::GpuLifetimeTracker::DeferredScope wowee_gpu_deferred_scope_

#else

inline constexpr bool kGpuLifetimeDebug = false;
#define WOWEE_GPU_LIFETIME(call) ((void)0)
#define WOWEE_GPU_DEFERRED_SCOPE() ((void)0)

#endif

// Every frame slot's queue must be empty after a drain; returns the number of
// callbacks left behind (0 is the invariant), for the debug assertion and tests.
template <typename Queue, size_t Frames>
size_t gpuDeferredLeftAfterDrain(const Queue (&queues)[Frames]) {
    size_t left = 0;
    for (const auto& queue : queues) left += queue.size();
    return left;
}

} // namespace wowee::rendering
