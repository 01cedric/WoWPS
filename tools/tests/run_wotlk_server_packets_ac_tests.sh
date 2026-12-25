#!/usr/bin/env bash
# The client's WotLK SMSG parsers fed packets written in AzerothCore 4e80596's order (wotlk_server_packets_ac_test.cpp).
# world_packets.cpp pulls game_utils.hpp -> core/application.hpp, so SDL2 and Vulkan headers must be on the include
# path (CXXFLAGS="-I..." where they are not installed system-wide).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
EXTRA=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA <<< "$CXXFLAGS"; fi
SRC=(world_packets world_packets_economy world_packets_entity world_packets_social world_packets_world
     calendar_data session_packets notice_packets warden_packets movement_packets spline_packet opcode_table
     character)
FILES=()
for s in "${SRC[@]}"; do FILES+=("$ROOT/src/game/$s.cpp"); done
"${CXX:-c++}" -std=c++20 -O0 -g1 -ffunction-sections -fdata-sections -DGLM_ENABLE_EXPERIMENTAL "${FLAGS[@]}" "${EXTRA[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/wotlk_server_packets_ac_test.cpp" "${FILES[@]}" \
    "$ROOT/src/network/packet.cpp" "$ROOT/src/core/logger.cpp" "$ROOT/src/auth/crypto.cpp" \
    -Wl,--gc-sections -pthread -lz -lcrypto -o "$TEST_DIR/test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" \
    "$TEST_DIR/test" "$ROOT/Data/expansions/wotlk/opcodes.json" | grep -v '^\['
