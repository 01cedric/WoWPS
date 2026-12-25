#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
# The synthetic Sunken Temple conditions replace only their own owners' rows; the
# generated GO conditions (the Gong's GetData(148917) rows) stay reachable.
python3 "$ROOT/tools/tests/merge_go_smart_fixture.py" --conditions "$ROOT/include/game/local_npc_smart_conditions_generated.inc" \
    "$ROOT/tools/tests/local_go_smart_conditions_sunken_temple_fixture.inc" "$TEST_DIR/go_smart_conditions.inc"
if [ "${WOWPS_TEST_INCLUDE_GENERATED_GO_PROFILES:-0}" = 1 ]; then
    # The SQL owners these cases pin moved from the dynamic closure into the
    # installed generated rows; read those, with the fixture as overlay.
    GO_PROFILE_FLAGS=('-DWOWPS_TEST_GO_SMART_PROFILES="game/local_go_smart_profiles_generated.inc"'
        '-DWOWPS_TEST_GO_SMART_LISTS="game/local_go_smart_lists_generated.inc"'
        '-DWOWPS_TEST_GO_SMART_FIXTURE_PROFILES="local_go_smart_profiles_fixture.inc"'
        '-DWOWPS_TEST_GO_SMART_FIXTURE_LISTS="local_go_smart_lists_fixture.inc"'
        "-DWOWPS_TEST_GO_SMART_CONDITIONS=\"$TEST_DIR/go_smart_conditions.inc\""
        -DWOWPS_TEST_INCLUDE_GENERATED_GO_PROFILES=1
        -I"$ROOT/tools/tests")
else
    # Fixture owners replace their generated rows; every other generated owner
    # stays reachable for the SQL-pinned cases (formerly via the dynamic closure).
    python3 "$ROOT/tools/tests/merge_go_smart_fixture.py" "$ROOT/include/game/local_go_smart_profiles_generated.inc" \
        "$ROOT/tools/tests/local_go_smart_profiles_fixture.inc" "$TEST_DIR/go_smart_profiles.inc"
    python3 "$ROOT/tools/tests/merge_go_smart_fixture.py" "$ROOT/include/game/local_go_smart_lists_generated.inc" \
        "$ROOT/tools/tests/local_go_smart_lists_fixture.inc" "$TEST_DIR/go_smart_lists.inc"
    GO_PROFILE_FLAGS=(-I"$ROOT/tools/tests" "-DWOWPS_TEST_GO_SMART_PROFILES=\"$TEST_DIR/go_smart_profiles.inc\"" \
        "-DWOWPS_TEST_GO_SMART_LISTS=\"$TEST_DIR/go_smart_lists.inc\"" \
        "-DWOWPS_TEST_GO_SMART_CONDITIONS=\"$TEST_DIR/go_smart_conditions.inc\"")
fi
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
"${CXX:-c++}" -std=c++20 -O0 -g0 -ffunction-sections -fdata-sections "${SAN_FLAGS[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "${GO_PROFILE_FLAGS[@]}" \
    "$ROOT/tools/tests/local_go_smart_animation_test.cpp" "$ROOT/src/game/local_gameplay.cpp" "$ROOT/src/game/local_melee.cpp" \
    "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp" "$ROOT/src/game/local_world_catalog.cpp" \
    "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
    -Wl,--gc-sections -pthread -o "$TEST_DIR/local_go_smart_animation_test"
"$TEST_DIR/local_go_smart_animation_test"
