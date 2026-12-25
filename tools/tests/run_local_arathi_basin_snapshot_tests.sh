#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
SAN_FLAGS=()
if [ "${SANITIZE:-0}" = 1 ]; then SAN_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
EXTRA_FLAGS=()
if [ -n "${CXXFLAGS:-}" ]; then read -r -a EXTRA_FLAGS <<< "$CXXFLAGS"; fi
"${CXX:-c++}" -std=c++20 -Wall -Wextra -Werror -Wpedantic "${SAN_FLAGS[@]}" "${EXTRA_FLAGS[@]}" \
    -I"$ROOT/include" "$ROOT/tools/tests/local_arathi_basin_snapshot_test.cpp" \
    -o "$TEST_DIR/local_arathi_basin_snapshot_test"
"$TEST_DIR/local_arathi_basin_snapshot_test"
