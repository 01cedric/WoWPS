#pragma once

#include <cstddef>
#include <cstdint>

namespace wowee::rendering {

// GPU memory pressure from the allocator's per-heap budget (VMA's
// vmaGetHeapBudgets: usage = bytes this process holds in the heap, budget =
// what the driver says it may use, or 80 % of the heap when
// VK_EXT_memory_budget is absent). Only device-local heaps decide: a full
// host-visible staging heap is not a reason to stop streaming terrain.
//
// The policy is a pure function so a test can run it; VkContext samples the
// heaps once per frame and stores the result, and terrain workers read it.
struct GpuHeapSample {
    uint64_t usage = 0;
    uint64_t budget = 0;
    bool deviceLocal = false;
};

enum class GpuHeapPressure : uint8_t { None, High, Severe };

// High from 85 % of a device-local heap's budget, Severe from 95 %.
inline constexpr uint32_t kGpuHeapHighPermille = 850;
inline constexpr uint32_t kGpuHeapSeverePermille = 950;

inline GpuHeapPressure classifyGpuHeaps(const GpuHeapSample* heaps, size_t count) {
    bool anyDeviceLocal = false;
    for (size_t i = 0; i < count; ++i) anyDeviceLocal |= heaps[i].deviceLocal;
    GpuHeapPressure worst = GpuHeapPressure::None;
    for (size_t i = 0; i < count; ++i) {
        const GpuHeapSample& h = heaps[i];
        // Unified-memory devices may expose no heap flagged device-local;
        // then every heap is what the GPU draws from.
        if (anyDeviceLocal && !h.deviceLocal) continue;
        if (h.budget == 0) continue;  // unknown budget is not evidence of pressure
        const uint64_t permille = h.usage >= h.budget ? 1000 : h.usage * 1000 / h.budget;
        if (permille >= kGpuHeapSeverePermille) return GpuHeapPressure::Severe;
        if (permille >= kGpuHeapHighPermille) worst = GpuHeapPressure::High;
    }
    return worst;
}

} // namespace wowee::rendering
