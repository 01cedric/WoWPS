#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O0 -g0 -ffunction-sections -fdata-sections \
    -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/local_object_quest_catalog_test.cpp" "$ROOT/src/game/local_world_catalog.cpp" \
    -Wl,--gc-sections -o "$TEST_DIR/object-quests"
"$TEST_DIR/object-quests" "$ROOT/assets/local_realm/catalog"
