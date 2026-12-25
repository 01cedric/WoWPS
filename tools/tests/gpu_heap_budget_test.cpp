// GPU heap budget policy (include/rendering/gpu_heap_budget.hpp), the rule
// VkContext::sampleGpuHeapPressure applies to vmaGetHeapBudgets each frame and
// TerrainManager's workers obey (one probe tile per second under Severe).
#include "rendering/gpu_heap_budget.hpp"
#include "rendering/terrain_preparation_budget.hpp"
#include <cassert>
#include <cstdio>
using namespace wowee::rendering;
static constexpr uint64_t MiB = 1024ull * 1024;
int main() {
    // Discrete GPU: 8 GiB device-local heap + host heap.
    GpuHeapSample d[2] = {{1000 * MiB, 6553 * MiB, true}, {7000 * MiB, 7000 * MiB, false}};
    assert(classifyGpuHeaps(d, 2) == GpuHeapPressure::None);     // full host heap does not count
    d[0].usage = 5600 * MiB; assert(classifyGpuHeaps(d, 2) == GpuHeapPressure::High);
    d[0].usage = 6300 * MiB; assert(classifyGpuHeaps(d, 2) == GpuHeapPressure::Severe);
    d[0].usage = 9000 * MiB; assert(classifyGpuHeaps(d, 2) == GpuHeapPressure::Severe); // over budget
    // Boundaries are exactly 85 % and 95 %.
    GpuHeapSample b{849, 1000, true}; assert(classifyGpuHeaps(&b, 1) == GpuHeapPressure::None);
    b.usage = 850; assert(classifyGpuHeaps(&b, 1) == GpuHeapPressure::High);
    b.usage = 949; assert(classifyGpuHeaps(&b, 1) == GpuHeapPressure::High);
    b.usage = 950; assert(classifyGpuHeaps(&b, 1) == GpuHeapPressure::Severe);
    // Unified memory without a device-local flag: every heap decides.
    GpuHeapSample u[1] = {{960 * MiB, 1000 * MiB, false}};
    assert(classifyGpuHeaps(u, 1) == GpuHeapPressure::Severe);
    // An unknown (zero) budget is no evidence; no heaps at all is no pressure.
    GpuHeapSample z{5 * MiB, 0, true}; assert(classifyGpuHeaps(&z, 1) == GpuHeapPressure::None);
    assert(classifyGpuHeaps(nullptr, 0) == GpuHeapPressure::None);
    // The worst device-local heap wins.
    GpuHeapSample m[3] = {{10, 100, true}, {90, 100, true}, {99, 100, false}};
    assert(classifyGpuHeaps(m, 3) == GpuHeapPressure::High);

    // Under Severe the workers ask TerrainPreparationBudget with pressure set:
    // one tile at a time, at most one per second, never a permanent stall.
    TerrainPreparationBudget budget;
    using A = TerrainPreparationBudget::Admission;
    assert(budget.acquire(size_t(-1), true, 5000) == A::PressureProbe);
    { auto lease = budget.lease();
      assert(budget.acquire(size_t(-1), true, 7000) == A::Wait); }  // one outstanding
    assert(budget.acquire(size_t(-1), true, 5500) == A::Wait);       // < 1 s since the probe
    assert(budget.acquire(size_t(-1), true, 6000) == A::PressureProbe);
    budget.release();
    assert(budget.acquire(size_t(-1), false, 6100) == A::Normal);   // pressure gone: normal again
    std::puts("gpu heap budget: OK");
}
