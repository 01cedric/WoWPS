#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O1 -g -I"$ROOT/include" -I"$ROOT/extern" \
    "$ROOT/tools/tests/local_motion_transport_test.cpp" "$ROOT/src/game/local_travel.cpp" "$ROOT/src/core/logger.cpp" \
    -pthread -o "$TEST_DIR/local_motion_transport_test"
"$TEST_DIR/local_motion_transport_test"
