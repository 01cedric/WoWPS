// MemoryMonitor (src/core/memory_monitor.cpp) compiled unchanged, once with
// the PS4 branch (flexible-memory query stubbed) and once with the Linux one.
#include "core/memory_monitor.hpp"
#include <cassert>
#include <cstdio>
#ifdef WOWEE_PS4
#include "platform/ps4/cpu_memory.hpp"
#endif
using wowee::core::MemoryMonitor;
static constexpr size_t MiB = 1024ull * 1024;
int main() {
    auto& m = MemoryMonitor::getInstance();
    m.initialize();
#ifdef WOWEE_PS4
    namespace p = wowee::platform::ps4;
    assert(m.getTotalRAM() == p::kCpuMemoryBudgetLimit);
    auto set = [](size_t b, bool ok) { p::g_testAvailable = {b, ok ? 0 : -1, ok}; };
    // Plenty of room: no pressure, cache gets a quarter capped at 32 MiB.
    set(400 * MiB, true);
    assert(!m.isMemoryPressure() && !m.isSevereMemoryPressure());
    assert(m.getRecommendedCacheBudget() == p::kCpuCacheBudgetLimit);
    set(64 * MiB, true);
    assert(m.getRecommendedCacheBudget() == 16 * MiB);
    assert(!m.isMemoryPressure());
    // Below 32 MiB: pressure; below 16 MiB: severe (stops background loading).
    set(24 * MiB, true);
    assert(m.isMemoryPressure() && !m.isSevereMemoryPressure());
    set(12 * MiB, true);
    assert(m.isMemoryPressure() && m.isSevereMemoryPressure());
    // Severe always implies pressure across the whole range.
    for (size_t b = 0; b <= 64 * MiB; b += MiB / 2) {
        set(b, true);
        assert(!m.isSevereMemoryPressure() || m.isMemoryPressure());
    }
    // A failed query is not proof of exhaustion: no stall, but no cache either.
    set(0, false);
    assert(!m.isMemoryPressure() && !m.isSevereMemoryPressure());
    assert(m.getRecommendedCacheBudget() == 0);
    std::puts("memory monitor (PS4 branch): OK");
#else
    assert(m.getTotalRAM() > 0);
    const size_t avail = m.getAvailableRAM();
    assert(avail > 0 && avail <= m.getTotalRAM());
    const size_t budget = m.getRecommendedCacheBudget();
    assert(budget <= avail / 2 + 1 && budget <= 16ull * 1024 * MiB);
    // Desktop thresholds: pressure < 10 %, severe < 15 % of RAM. Note that on
    // desktop "severe" therefore fires before "pressure" (known deviation; the
    // PS4 branch above has severe strictly inside pressure).
    const bool p10 = avail < m.getTotalRAM() * 10 / 100;
    const bool p15 = avail < m.getTotalRAM() * 15 / 100;
    assert(m.isMemoryPressure() == p10 || m.getAvailableRAM() != avail);
    assert(m.isSevereMemoryPressure() == p15 || m.getAvailableRAM() != avail);
    std::puts("memory monitor (desktop branch): OK");
#endif
    return 0;
}
