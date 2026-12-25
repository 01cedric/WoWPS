#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-g1 -fsanitize=address,undefined -fno-omit-frame-pointer); fi
"${CXX:-c++}" -std=c++20 -O0 -g0 -ffunction-sections -fdata-sections "${SAN_FLAGS[@]}" \
 -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/tools/tests" \
 '-DWOWPS_TEST_GO_SMART_PROFILES="local_go_smart_profiles_fixture.inc"' \
 '-DWOWPS_TEST_GO_SMART_LISTS="local_go_smart_lists_fixture.inc"' \
 '-DWOWPS_TEST_GO_SMART_CONDITIONS="local_go_smart_conditions_sunken_temple_fixture.inc"' \
 "$ROOT/tools/tests/local_go_dialogue_state_test.cpp" "$ROOT/src/game/local_melee.cpp" \
 "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp" \
 "$ROOT/src/game/local_world_catalog.cpp" "$ROOT/src/core/logger.cpp" \
 -Wl,--gc-sections -pthread -o "$TEST_DIR/go-dialogue"
"$TEST_DIR/go-dialogue"
