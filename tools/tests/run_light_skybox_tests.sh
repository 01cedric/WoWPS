#!/usr/bin/env bash
# LightSkybox model selection through the real LightingManager.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -ffunction-sections -fdata-sections -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -pthread \
 "$ROOT/tools/tests/light_skybox_test.cpp" "$ROOT/src/rendering/lighting_manager.cpp" "$ROOT/src/rendering/zone_ambience.cpp" "$ROOT/src/core/logger.cpp" \
 -Wl,--gc-sections -o "$TEMP/light-skybox"
"$TEMP/light-skybox"
