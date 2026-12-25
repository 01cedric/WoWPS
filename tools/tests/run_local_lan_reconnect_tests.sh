#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
"${CXX:-c++}" -std=c++20 -O1 -g -ffunction-sections -fdata-sections "${SAN_FLAGS[@]}" \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/local_lan_reconnect_test.cpp" "$ROOT/src/game/local_gameplay.cpp" "$ROOT/src/game/local_melee.cpp" \
    "$ROOT/src/game/local_services.cpp" "$ROOT/src/game/local_travel.cpp" \
    "$ROOT/src/game/local_bots.cpp" "$ROOT/src/game/local_world_catalog.cpp" \
    "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
    -Wl,--gc-sections -pthread -o "$TEST_DIR/local_lan_reconnect_test"
"$TEST_DIR/local_lan_reconnect_test"
# 4.1665 LAN256 discovery: the escape byte and the 16-bit version
"${CXX:-c++}" -std=c++20 -O1 -I"$ROOT/include" -I"$ROOT/extern" "$ROOT/tools/tests/lan_version_widening_test.cpp" -o "$TEST_DIR/lan_version_widening_test"
"$TEST_DIR/lan_version_widening_test"
# 4.1669 LAN257: the possessor on the NPC snapshot and the mounted duel
bash "$ROOT/tools/tests/run_lan_possess_mounted_duel_tests.sh"
