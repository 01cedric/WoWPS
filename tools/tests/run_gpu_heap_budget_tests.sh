#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O0 -I"$ROOT/include" "$ROOT/tools/tests/gpu_heap_budget_test.cpp" -o "$TEST_DIR/gpu_heap_budget"
"$TEST_DIR/gpu_heap_budget"
# The wiring the policy depends on: sampled every frame, read by the workers.
grep -q 'vmaGetHeapBudgets(allocator, budgets)' "$ROOT/src/rendering/vk_context.cpp"
grep -q 'sampleGpuHeapPressure();' "$ROOT/src/rendering/vk_context.cpp"
grep -q 'vkCtx->gpuHeapPressure() == GpuHeapPressure::Severe' "$ROOT/src/rendering/terrain_manager.cpp"
[ "$(grep -c 'gpuHeapSevere_.load' "$ROOT/src/rendering/terrain_manager.cpp")" -ge 2 ]
echo "gpu heap budget wiring: OK"
