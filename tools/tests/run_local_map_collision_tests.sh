#!/usr/bin/env bash
# 4.1894 the realm's runtime static collision (include/game/local_map_collision.hpp) against synthetic client files built
# by the test, and the straight-path fallback.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$(mktemp -d)}"
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++20 -O1 -g -DGLM_ENABLE_EXPERIMENTAL ${CXXFLAGS:-} \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/src" -I"$ROOT/extern/recastnavigation/Recast/Include" -I"$ROOT/extern/recastnavigation/Detour/Include" \
    "$ROOT/tools/tests/local_map_collision_test.cpp" "$ROOT/src/game/local_map_collision.cpp" "$ROOT/src/game/local_map_area.cpp" "$ROOT/src/game/local_navmesh.cpp" "$ROOT"/extern/recastnavigation/Recast/Source/*.cpp "$ROOT"/extern/recastnavigation/Detour/Source/*.cpp \
    "$ROOT/src/pipeline/adt_loader.cpp" "$ROOT/src/pipeline/adt_alpha.cpp" "$ROOT/src/pipeline/wdt_loader.cpp" \
    "$ROOT/src/pipeline/wmo_loader.cpp" "$ROOT/src/pipeline/m2_loader.cpp" "$ROOT/src/core/logger.cpp" -pthread \
    -o "$BUILD_DIR/local_map_collision_test"
"$BUILD_DIR/local_map_collision_test"
