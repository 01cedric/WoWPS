#!/usr/bin/env bash
# 4.1551 WotLK SMSG_LOG_XPGAIN and SMSG_SPELL_START target readers against AzerothCore 4e80596.
# 4.1552 guild bank list, calendar holidays, monster move paths.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
EXTRA=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA <<< "$CXXFLAGS"; fi
"${CXX:-c++}" -std=c++20 -O0 -g1 -ffunction-sections -fdata-sections "${FLAGS[@]}" "${EXTRA[@]}" \
    -DGLM_ENABLE_EXPERIMENTAL -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/wotlk_packet_layout_test.cpp" "$ROOT/src/game/world_packets_entity.cpp" \
    "$ROOT/src/game/world_packets_economy.cpp" \
    "$ROOT/src/game/calendar_data.cpp" "$ROOT/src/game/spline_packet.cpp" \
    "$ROOT/src/network/packet.cpp" "$ROOT/src/core/logger.cpp" \
    -Wl,--gc-sections -pthread -lz -o "$TEST_DIR/test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" \
    "$TEST_DIR/test"
