#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEMP="$(mktemp -d)"; trap 'rm -rf "$TEMP"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -w -DGLM_ENABLE_EXPERIMENTAL -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/src" -pthread \
  "$ROOT/tools/tests/distant_terrain_test.cpp" "$ROOT/src/pipeline/wdl_loader.cpp" "$ROOT/src/pipeline/terrain_mesh.cpp" \
  "$ROOT/src/pipeline/adt_loader.cpp" "$ROOT/src/core/logger.cpp" -o "$TEMP/distant_terrain_test"
cd "$ROOT" && "$TEMP/distant_terrain_test"
