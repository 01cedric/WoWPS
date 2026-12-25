#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
EXTRA=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA <<< "$CXXFLAGS"; fi
"${CXX:-c++}" -std=c++20 -O0 -g1 -ffunction-sections -fdata-sections "${FLAGS[@]}" "${EXTRA[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/stable_pet_packet_test.cpp" "$ROOT/src/game/world_packets_economy.cpp" \
    "$ROOT/src/network/packet.cpp" "$ROOT/src/game/opcode_table.cpp" "$ROOT/src/core/logger.cpp" \
    -Wl,--gc-sections -pthread -o "$TEST_DIR/test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" \
    "$TEST_DIR/test" "$ROOT/Data/expansions/wotlk/opcodes.json"
