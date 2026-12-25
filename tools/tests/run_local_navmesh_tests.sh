#!/usr/bin/env bash
# 4.1899 P03 runtime navigation tiles and PathGenerator (include/game/local_navmesh.hpp) on synthetic geometry.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$(mktemp -d)}"
mkdir -p "$BUILD_DIR"
R="$ROOT/extern/recastnavigation"
"${CXX:-c++}" -std=c++20 ${OPT:--O1} -g1 ${CXXFLAGS:-} \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$R/Recast/Include" -I"$R/Detour/Include" \
    "$ROOT/tools/tests/local_navmesh_test.cpp" "$ROOT/src/game/local_navmesh.cpp" \
    "$R"/Recast/Source/*.cpp "$R"/Detour/Source/*.cpp -w \
    -pthread -o "$BUILD_DIR/local_navmesh_test"
"$BUILD_DIR/local_navmesh_test"
