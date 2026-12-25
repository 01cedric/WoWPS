#!/usr/bin/env bash
# Trajectory casting (castFlags 0x02) against AzerothCore 4e80596 (trajectory_cast_ac_test.cpp).
# opcode_table pulls headers that need SDL2 / Vulkan on the include path (CXXFLAGS="-I..." where not installed).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
EXTRA=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA <<< "$CXXFLAGS"; fi
"${CXX:-c++}" -std=c++20 -O0 -g1 -ffunction-sections -fdata-sections -DGLM_ENABLE_EXPERIMENTAL "${EXTRA[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/trajectory_cast_ac_test.cpp" "$ROOT/src/game/trajectory_cast.cpp" "$ROOT/src/game/opcode_table.cpp" \
    "$ROOT/src/network/packet.cpp" "$ROOT/src/core/logger.cpp" "$ROOT/src/pipeline/dbc_loader.cpp" \
    -Wl,--gc-sections -pthread -lz -o "$TEST_DIR/test"
"$TEST_DIR/test" "$ROOT/Data/expansions/wotlk/opcodes.json" | grep -v '^\['
