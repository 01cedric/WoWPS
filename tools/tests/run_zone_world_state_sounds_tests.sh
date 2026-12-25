#!/usr/bin/env bash
# 4.1866 WorldStateZoneSounds.dbc lookups (ZoneManager), against the user's client DBCs when present.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
FLAGS=(-std=c++20 -O1 -g -ffunction-sections -fdata-sections -DGLM_ENABLE_EXPERIMENTAL -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/src" -pthread)
"${CXX:-c++}" "${FLAGS[@]}" "$ROOT/tools/tests/zone_world_state_sounds_test.cpp" \
 "$ROOT/src/game/zone_manager.cpp" "$ROOT/src/pipeline/dbc_loader.cpp" "$ROOT/src/core/logger.cpp" \
 -Wl,--gc-sections -o "$TEMP/zone-world-state-sounds"
"$TEMP/zone-world-state-sounds" "$@"
