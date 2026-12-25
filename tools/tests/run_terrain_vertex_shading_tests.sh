#!/usr/bin/env bash
# MCCV vertex shading and MCSH baked shadows from a synthetic ADT through the
# game's ADT loader and terrain mesh generator.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -DGLM_ENABLE_EXPERIMENTAL -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/src" \
  "$ROOT/tools/tests/terrain_vertex_shading_test.cpp" "$ROOT/src/pipeline/adt_loader.cpp" "$ROOT/src/pipeline/terrain_mesh.cpp" \
  "$ROOT/src/core/logger.cpp" -pthread -o "$TEST_DIR/terrain_vertex_shading"
cd "$ROOT" && "$TEST_DIR/terrain_vertex_shading"
