#!/usr/bin/env bash
# 4.1895 timed achievement criteria (include/game/local_achievements.hpp) against the generated criteria rows.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OWN_BUILD=0; if [ -z "${BUILD_DIR:-}" ]; then BUILD_DIR="$(mktemp -d)"; OWN_BUILD=1; fi
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++20 -O0 -g -DGLM_ENABLE_EXPERIMENTAL ${CXXFLAGS:-} \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" -I"$ROOT/src" \
    "$ROOT/tools/tests/local_achievement_timed_test.cpp" -o "$BUILD_DIR/local_achievement_timed_test"
"$BUILD_DIR/local_achievement_timed_test"
[ "$OWN_BUILD" = 1 ] && rm -rf "$BUILD_DIR"
exit 0
