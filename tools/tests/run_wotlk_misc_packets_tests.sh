#!/usr/bin/env bash
# 4.1874 WotLK guild permission/withdraw-money, guild emblem, tabard, petition and inspect packets against AzerothCore 4e80596.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
"${CXX:-c++}" -std=c++20 -O0 -g1 -DGLM_ENABLE_EXPERIMENTAL -I"$ROOT/include" -I"$ROOT/extern" -I"$ROOT/extern/glm" \
    "$ROOT/tools/tests/wotlk_misc_packets_test.cpp" "$ROOT/src/network/packet.cpp" "$ROOT/src/core/logger.cpp" \
    -pthread -o "$TEST_DIR/test"
"$TEST_DIR/test"
