#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
if [ "$#" -ne 1 ]; then
    echo "Usage: run_local_shared_combat_tests.sh DBC_DIRECTORY" >&2
    exit 2
fi
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
# The suite drives the real authority tick with the real client importer over
# the shipped catalog (its second argument, read by the shipped reader) and
# includes src/game/local_realm.cpp directly for the host's datagram handlers
# and the codec constants, so that translation unit must not also be compiled
# here.
# Each translation unit is compiled on its own with line tables only (-g1): one
# compiler process holding local_gameplay.cpp with full debug info, or several
# units in one invocation, ran out of memory on a 16 GB machine. OPT overrides
# the optimisation level (OPT=-O0 where memory is shorter still).
FLAGS=(-std=c++20 "${OPT:--O1}" -g1 -ffunction-sections -fdata-sections "${SAN_FLAGS[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/tools/tests")
OBJECTS=()
for unit in tools/tests/local_shared_combat_test src/game/local_gameplay src/game/local_melee src/game/local_services \
            src/game/local_travel src/game/local_bots src/game/local_world_catalog src/pipeline/dbc_loader src/core/logger; do
    object="$TEST_DIR/${unit##*/}.o"
    "${CXX:-c++}" "${FLAGS[@]}" -c "$ROOT/$unit.cpp" -o "$object"
    OBJECTS+=("$object")
done
"${CXX:-c++}" "${FLAGS[@]}" "${OBJECTS[@]}" -Wl,--gc-sections -pthread -o "$TEST_DIR/local_shared_combat_test"
ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" \
    "$TEST_DIR/local_shared_combat_test" "$1" "$ROOT/assets/local_realm/catalog"
