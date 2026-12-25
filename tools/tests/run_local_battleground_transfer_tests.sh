#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
COMPILER=("${CXX:-c++}")
if [ "${WOWPS_TEST_OBJECT_CACHE:-0}" = 1 ]; then COMPILER=(python3 "$ROOT/tools/tests/runtime_object_cache.py" --compiler "${CXX:-c++}" --); fi
EXTRA_FLAGS=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA_FLAGS <<< "$CXXFLAGS"; fi
"${COMPILER[@]}" -std=c++20 -O0 -g -D_DEFAULT_SOURCE -ffunction-sections -fdata-sections "${SAN_FLAGS[@]}" "${EXTRA_FLAGS[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/local_battleground_transfer_test.cpp" \
    "$ROOT/src/game/local_gameplay.cpp" "$ROOT/src/game/local_melee.cpp" \
    "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp" \
    "$ROOT/src/game/local_bots.cpp" "$ROOT/src/game/local_world_catalog.cpp" \
    "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
    -Wl,--gc-sections -pthread -o "$TEST_DIR/local_battleground_transfer_test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" "$TEST_DIR/local_battleground_transfer_test" "$TEST_DIR/realm"
