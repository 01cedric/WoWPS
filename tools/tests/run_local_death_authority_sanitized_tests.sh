#!/usr/bin/env bash
# Additional bounded O0/sanitized actual authority/codec regression. The original
# O1 runner remains unchanged; authored pinned catalog, not original DBC proof.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
COMPILER=("${CXX:-clang++-18}")
if [ "${WOWPS_TEST_OBJECT_CACHE:-0}" = 1 ]; then COMPILER=(python3 "$ROOT/tools/tests/runtime_object_cache.py" --compiler "${CXX:-clang++-18}" --); fi
"${COMPILER[@]}" -std=c++20 -O0 -g -ffunction-sections -fdata-sections \
 -fsanitize=address,undefined -fno-omit-frame-pointer \
 -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
 "$ROOT/tools/tests/local_death_authority_test.cpp" \
 "$ROOT/src/game/local_gameplay.cpp" "$ROOT/src/game/local_melee.cpp" \
 "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp" \
 "$ROOT/src/game/local_bots.cpp" "$ROOT/src/game/local_world_catalog.cpp" \
 "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
 -Wl,--gc-sections -pthread -o "$TEST_DIR/local_death_test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" \
 "$TEST_DIR/local_death_test" "$ROOT/assets/local_realm/catalog"
