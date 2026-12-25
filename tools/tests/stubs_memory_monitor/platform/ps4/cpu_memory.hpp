#pragma once
// Stand-in for the console-only header: the real budgets from cpu_budget.hpp,
// with the flexible-memory query answered from a value the test sets.
#include <cstddef>
#include <cstdint>
#include "platform/ps4/cpu_budget.hpp"
namespace wowee::platform::ps4 {
struct AvailableCpuMemory { size_t bytes = 0; int32_t status = 0; bool measured = false; };
inline AvailableCpuMemory g_testAvailable{};
inline AvailableCpuMemory queryAvailableCpuMemory() { return g_testAvailable; }
}
