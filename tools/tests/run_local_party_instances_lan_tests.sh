#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
COMPILER=("${CXX:-c++}")
OPT_FLAGS=(-O1 -g)
if [ "${WOWPS_TEST_LOW_MEMORY:-0}" = 1 ]; then OPT_FLAGS=(-O0 -g0); fi
GO_FLAGS=()
if [ "${WOWPS_TEST_STATUE_TRANSACTION:-0}" = 1 ]; then
    GO_FLAGS=(-DWOWPS_TEST_STATUE_TRANSACTION=1 -I"$ROOT/tools/tests"
        '-DWOWPS_TEST_GO_SMART_PROFILES="local_go_smart_profiles_fixture.inc"'
        '-DWOWPS_TEST_GO_SMART_LISTS="local_go_smart_lists_fixture.inc"'
        '-DWOWPS_TEST_GO_SMART_CONDITIONS="local_go_smart_conditions_sunken_temple_fixture.inc"')
fi
if [ "${WOWPS_TEST_OBJECT_CACHE:-0}" = 1 ]; then COMPILER=(python3 "$ROOT/tools/tests/runtime_object_cache.py" --compiler "${CXX:-c++}" --); fi
"${COMPILER[@]}" -std=c++20 "${OPT_FLAGS[@]}" -ffunction-sections -fdata-sections "${SAN_FLAGS[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" "${GO_FLAGS[@]}" \
    "$ROOT/tools/tests/local_party_instances_lan_test.cpp" "$ROOT/src/game/local_gameplay.cpp" "$ROOT/src/game/local_melee.cpp" \
    "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp" \
    "$ROOT/src/game/local_bots.cpp" "$ROOT/src/game/local_world_catalog.cpp" \
    "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
    -Wl,--gc-sections -pthread -o "$TEST_DIR/local_party_instances_lan_test"
"$TEST_DIR/local_party_instances_lan_test" "$ROOT/assets/local_realm/catalog"
