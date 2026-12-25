#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-g1 -fsanitize=address,undefined -fno-omit-frame-pointer); fi
LINK_FLAGS=()
if [ "${WOWPS_TEST_LLD:-0}" = 1 ]; then LINK_FLAGS=(-fuse-ld=lld); fi
"${CXX:-c++}" -std=c++20 -O0 -g0 -ffunction-sections -fdata-sections "${SAN_FLAGS[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/tools/tests" \
    '-DWOWPS_TEST_GO_SMART_PROFILES="local_go_animation_lan_profiles_fixture.inc"' \
    "$ROOT/tools/tests/local_go_animation_lan_test.cpp" "$ROOT/src/game/local_gameplay.cpp" "$ROOT/src/game/local_melee.cpp" \
    "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp" "$ROOT/src/game/local_bots.cpp" \
    "$ROOT/src/game/local_world_catalog.cpp" "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
    "${LINK_FLAGS[@]}" -Wl,--gc-sections -pthread -o "$TEST_DIR/go-animation-lan"
WOWPS_TEST_CASE_TMPDIR="$TEST_DIR" "$TEST_DIR/go-animation-lan"
