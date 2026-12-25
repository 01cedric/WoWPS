#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_DIR="$(mktemp -d)"
trap 'rm -rf "$TEST_DIR"' EXIT
STUBS="$ROOT/tools/tests/stubs_memory_monitor"
for mode in ps4 desktop; do
  defs=""; [ "$mode" = ps4 ] && defs="-DWOWEE_PS4"
  "${CXX:-c++}" -std=c++20 -O0 $defs -I"$STUBS" -I"$ROOT/include" \
    "$ROOT/tools/tests/memory_monitor_test.cpp" "$ROOT/src/core/memory_monitor.cpp" \
    -o "$TEST_DIR/mm_$mode"
  "$TEST_DIR/mm_$mode"
done
