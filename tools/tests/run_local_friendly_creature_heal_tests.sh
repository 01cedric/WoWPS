#!/usr/bin/env bash
# 4.1898 a character's direct and periodic heals on a friendly creature.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
DBC_DIR="${1:-${WOWPS_DBC_DIR:-Data/dbc}}"
"${CXX:-c++}" -std=c++20 -O0 -ffunction-sections -fdata-sections ${CXXFLAGS:-} \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/local_friendly_creature_heal_test.cpp" "$ROOT/src/game/local_gameplay.cpp" "$ROOT/src/game/local_melee.cpp" \
    "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp" \
    "$ROOT/src/game/local_world_catalog.cpp" "$ROOT/src/pipeline/dbc_loader.cpp" \
    "$ROOT/src/core/logger.cpp" -Wl,--gc-sections -pthread -o "$TEST_DIR/local_friendly_creature_heal_test"
"$TEST_DIR/local_friendly_creature_heal_test" "$DBC_DIR"
